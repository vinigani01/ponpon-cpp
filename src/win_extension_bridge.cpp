#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "win_extension_bridge.hpp"

#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace ponpon {
namespace {

constexpr int kPortStart = 47832;
constexpr int kPortEnd = 47842;
constexpr size_t kMaxBodyBytes = 4096;
constexpr int64_t kPairingTtlMs = 90000;
constexpr int64_t kConnectedTimeoutMs = 12000;

int64_t nowEpochMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

void randomBytes(uint8_t* dst, size_t len) {
  if (BCryptGenRandom(nullptr, dst, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) {
    return;
  }
  // Fallback if BCryptGenRandom fails
  const uint64_t seed = static_cast<uint64_t>(nowEpochMs()) ^ reinterpret_cast<uintptr_t>(dst);
  uint64_t s = seed ? seed : 0x9e3779b97f4a7c15ULL;
  for (size_t i = 0; i < len; ++i) {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    dst[i] = static_cast<uint8_t>(s & 0xFFu);
  }
}

std::string generateHexToken32() {
  uint8_t buf[32] = {};
  randomBytes(buf, sizeof(buf));
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (uint8_t b : buf) {
    out.push_back(kHex[(b >> 4) & 0xFu]);
    out.push_back(kHex[b & 0xFu]);
  }
  return out;
}

std::string generatePairingCode() {
  static constexpr char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  uint8_t buf[8] = {};
  randomBytes(buf, sizeof(buf));
  std::string out;
  out.reserve(9);
  for (int i = 0; i < 8; ++i) {
    if (i == 4) out.push_back('-');
    out.push_back(kAlphabet[buf[i] % 32]);
  }
  return out;
}

bool timingSafeEqual(const std::string& a, const std::string& b) {
  if (a.empty() || a.size() != b.size()) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    diff |= static_cast<uint8_t>(a[i] ^ b[i]);
  }
  return diff == 0;
}

std::string toLowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

std::string toUpperAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

std::string trimAscii(const std::string& s) {
  size_t a = 0;
  size_t b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string jsonEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (char ch : s) {
    if (ch == '"' || ch == '\\') {
      out.push_back('\\');
      out.push_back(ch);
    } else if (static_cast<unsigned char>(ch) >= 0x20) {
      out.push_back(ch);
    }
  }
  return out;
}

// Lightweight flat JSON helpers (matches our tiny localhost extension protocol).
bool findJsonValuePos(const std::string& json, const char* key, size_t& outPos) {
  const std::string needle = std::string("\"") + key + "\"";
  size_t pos = json.find(needle);
  while (pos != std::string::npos) {
    size_t p = pos + needle.size();
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    if (p < json.size() && json[p] == ':') {
      ++p;
      while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
      outPos = p;
      return true;
    }
    pos = json.find(needle, pos + needle.size());
  }
  return false;
}

bool jsonGetString(const std::string& json, const char* key, std::string& out) {
  out.clear();
  size_t p = 0;
  if (!findJsonValuePos(json, key, p) || p >= json.size()) return false;
  if (json.compare(p, 4, "null") == 0) return false;
  if (json[p] != '"') return false;
  ++p;
  while (p < json.size() && json[p] != '"') {
    if (json[p] == '\\' && p + 1 < json.size()) {
      ++p;
    }
    out.push_back(json[p]);
    ++p;
  }
  return true;
}

bool jsonGetBool(const std::string& json, const char* key, bool& out) {
  size_t p = 0;
  if (!findJsonValuePos(json, key, p)) return false;
  if (json.compare(p, 4, "true") == 0) {
    out = true;
    return true;
  }
  if (json.compare(p, 5, "false") == 0) {
    out = false;
    return true;
  }
  return false;
}

bool jsonGetInt64(const std::string& json, const char* key, int64_t& out) {
  size_t p = 0;
  if (!findJsonValuePos(json, key, p) || p >= json.size()) return false;
  if (json.compare(p, 4, "null") == 0) return false;
  size_t end = p;
  if (json[end] == '-') ++end;
  while (end < json.size() && std::isdigit(static_cast<unsigned char>(json[end]))) ++end;
  if (end == p || (end == p + 1 && json[p] == '-')) return false;
  try {
    out = std::stoll(json.substr(p, end - p));
    return true;
  } catch (...) {
    return false;
  }
}

bool parseAllowedExtensionOrigin(const std::string& origin, std::string& outExtId) {
  outExtId.clear();
  if (origin.empty()) return true;
  const std::string low = toLowerAscii(trimAscii(origin));
  static constexpr const char* kPrefixes[] = {
      "chrome-extension://",
      "edge-extension://",
      "moz-extension://",
      "extension://",
  };
  for (const char* pref : kPrefixes) {
    const std::string p(pref);
    if (low.rfind(p, 0) == 0) {
      std::string id = low.substr(p.size());
      if (id.empty()) return false;
      for (char ch : id) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) {
          return false;
        }
      }
      outExtId = id;
      return true;
    }
  }
  return false;
}

void sendHttpResponse(
    SOCKET sock,
    int statusCode,
    const char* statusText,
    const std::string& jsonBody,
    const std::string& allowedOrigin) {
  std::ostringstream oss;
  oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n";
  if (statusCode != 204) {
    oss << "Content-Type: application/json; charset=utf-8\r\n";
    oss << "Content-Length: " << jsonBody.size() << "\r\n";
  } else {
    oss << "Content-Length: 0\r\n";
  }
  oss << "Cache-Control: no-store\r\n";
  oss << "X-Content-Type-Options: nosniff\r\n";
  if (!allowedOrigin.empty()) {
    oss << "Access-Control-Allow-Origin: " << allowedOrigin << "\r\n";
    oss << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    oss << "Access-Control-Allow-Headers: Content-Type, X-Ponpon-Token\r\n";
    oss << "Vary: Origin\r\n";
  }
  oss << "Connection: close\r\n\r\n";
  if (statusCode != 204) {
    oss << jsonBody;
  }
  const std::string full = oss.str();
  size_t sent = 0;
  while (sent < full.size()) {
    const int n = send(sock, full.data() + sent, static_cast<int>(full.size() - sent), 0);
    if (n <= 0) break;
    sent += static_cast<size_t>(n);
  }
}

} // namespace

ExtensionBridge::~ExtensionBridge() {
  stop();
}

void ExtensionBridge::start(const std::string& initialToken, const std::string& initialExtensionId) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialToken.size() >= 32) {
      bridgeToken_ = initialToken;
    } else if (bridgeToken_.empty()) {
      bridgeToken_ = generateHexToken32();
      authChanged_ = true;
    }
    pairedExtensionId_ = initialExtensionId;
  }
  if (running_.exchange(true)) return;
  thread_ = std::thread(&ExtensionBridge::workerLoop, this);
}

void ExtensionBridge::stop() {
  if (!running_.exchange(false)) return;
  if (thread_.joinable()) {
    thread_.join();
  }
  std::lock_guard<std::mutex> lock(mutex_);
  boundPort_ = 0;
}

void ExtensionBridge::setEnabled(bool enabled) {
  enabled_.store(enabled);
}

void ExtensionBridge::setFastPoll(bool fast) {
  fastPoll_.store(fast);
}

std::string ExtensionBridge::startPairingSession(int64_t nowMs, int64_t& outExpiresAtMs) {
  std::lock_guard<std::mutex> lock(mutex_);
  activePairingCode_ = generatePairingCode();
  pairingExpiresAtMs_ = nowMs + kPairingTtlMs;
  pairingAttempts_ = 0;
  outExpiresAtMs = pairingExpiresAtMs_;
  return activePairingCode_;
}

void ExtensionBridge::disconnectAndRevoke() {
  std::lock_guard<std::mutex> lock(mutex_);
  bridgeToken_ = generateHexToken32();
  pairedExtensionId_.clear();
  activePairingCode_.clear();
  pairingExpiresAtMs_ = 0;
  lastHeartbeatMs_ = 0;
  disconnectedFlag_ = true;
  pendingCloses_.clear();
  latest_ = BrowserPresence{};
  authChanged_ = true;
}

BrowserPresence ExtensionBridge::latestPresence(int64_t nowMs) const {
  std::lock_guard<std::mutex> lock(mutex_);
  BrowserPresence out = latest_;
  const bool fresh = !disconnectedFlag_ && lastHeartbeatMs_ > 0 && (nowMs - lastHeartbeatMs_) <= kConnectedTimeoutMs;
  out.extensionConnected = fresh;
  if (!fresh) {
    out.browserFocused = false;
    out.tabId = -1;
    out.rawDomainOrUrl.clear();
  }
  return out;
}

ExtensionBridgeStatus ExtensionBridge::getStatus(int64_t nowMs) {
  std::lock_guard<std::mutex> lock(mutex_);
  ExtensionBridgeStatus st{};
  st.running = running_.load() && boundPort_ > 0;
  st.port = boundPort_;
  st.paired = !pairedExtensionId_.empty();
  st.connected = st.paired && !disconnectedFlag_ && lastHeartbeatMs_ > 0 && (nowMs - lastHeartbeatMs_) <= kConnectedTimeoutMs;
  st.browserName = lastBrowserName_;
  if (!activePairingCode_.empty() && nowMs <= pairingExpiresAtMs_) {
    st.pairingCode = activePairingCode_;
    st.pairingExpiresAtMs = pairingExpiresAtMs_;
  } else {
    activePairingCode_.clear();
    pairingExpiresAtMs_ = 0;
  }
  st.authChanged = authChanged_;
  authChanged_ = false;
  st.bridgeToken = bridgeToken_;
  st.pairedExtensionId = pairedExtensionId_;
  return st;
}

void ExtensionBridge::queueCloseTab(int64_t tabId, const std::string& domain) {
  if (tabId < 0 || domain.empty()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  pendingCloses_.push_back({tabId, domain});
}

std::vector<TabCloseOutcome> ExtensionBridge::popCloseOutcomes() {
  std::vector<TabCloseOutcome> out;
  std::lock_guard<std::mutex> lock(mutex_);
  out.swap(closeOutcomes_);
  return out;
}

void ExtensionBridge::handleClient(uintptr_t sockValue) {
  SOCKET sock = static_cast<SOCKET>(sockValue);
  DWORD timeoutMs = 1500;
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
  setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

  std::string raw;
  raw.reserve(1024);
  char chunk[1024];
  size_t headerEnd = std::string::npos;
  size_t contentLength = 0;

  while (raw.size() < 8192 + kMaxBodyBytes) {
    const int n = recv(sock, chunk, sizeof(chunk), 0);
    if (n <= 0) break;
    raw.append(chunk, static_cast<size_t>(n));
    if (headerEnd == std::string::npos) {
      headerEnd = raw.find("\r\n\r\n");
      if (headerEnd != std::string::npos) {
        const std::string hdrsLow = toLowerAscii(raw.substr(0, headerEnd));
        const size_t clPos = hdrsLow.find("content-length:");
        if (clPos != std::string::npos) {
          size_t lineEnd = hdrsLow.find("\r\n", clPos);
          const std::string clStr = trimAscii(hdrsLow.substr(clPos + 15, lineEnd == std::string::npos ? std::string::npos : lineEnd - (clPos + 15)));
          try {
            contentLength = static_cast<size_t>(std::stoul(clStr));
          } catch (...) {
            contentLength = 0;
          }
          if (contentLength > kMaxBodyBytes) {
            sendHttpResponse(sock, 413, "Payload Too Large", R"({"ok":false,"error":"Payload exceeds 4KB."})", "");
            closesocket(sock);
            return;
          }
        }
      }
    }
    if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + contentLength) {
      break;
    }
  }

  if (headerEnd == std::string::npos) {
    closesocket(sock);
    return;
  }

  const std::string headerBlock = raw.substr(0, headerEnd);
  const std::string body = raw.substr(headerEnd + 4, contentLength);
  const size_t firstLineEnd = headerBlock.find("\r\n");
  const std::string requestLine = headerBlock.substr(0, firstLineEnd);

  std::istringstream rl(requestLine);
  std::string method, target;
  rl >> method >> target;
  const size_t qPos = target.find('?');
  const std::string path = (qPos == std::string::npos) ? target : target.substr(0, qPos);

  std::string origin;
  std::string suppliedToken;
  if (firstLineEnd != std::string::npos) {
    std::istringstream hs(headerBlock.substr(firstLineEnd + 2));
    std::string line;
    while (std::getline(hs, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const size_t col = line.find(':');
      if (col == std::string::npos) continue;
      const std::string k = toLowerAscii(trimAscii(line.substr(0, col)));
      const std::string v = trimAscii(line.substr(col + 1));
      if (k == "origin") origin = v;
      else if (k == "x-ponpon-token") suppliedToken = v;
    }
  }

  std::string originExtId;
  if (!parseAllowedExtensionOrigin(origin, originExtId)) {
    sendHttpResponse(sock, 403, "Forbidden", R"({"ok":false,"error":"Origin not permitted."})", "");
    closesocket(sock);
    return;
  }

  if (method == "OPTIONS") {
    sendHttpResponse(sock, 204, "No Content", "", origin);
    closesocket(sock);
    return;
  }

  const int64_t nowMs = nowEpochMs();

  if (method == "POST" && path == "/api/pair") {
    std::string code, browserName, extIdField;
    jsonGetString(body, "pairingCode", code);
    jsonGetString(body, "browserName", browserName);
    jsonGetString(body, "extensionId", extIdField);
    code = toUpperAscii(trimAscii(code));

    std::lock_guard<std::mutex> lock(mutex_);
    pairTimestampsMs_.erase(
        std::remove_if(pairTimestampsMs_.begin(), pairTimestampsMs_.end(), [&](int64_t t) { return nowMs - t > 10000; }),
        pairTimestampsMs_.end());
    if (pairTimestampsMs_.size() >= 8) {
      sendHttpResponse(sock, 429, "Too Many Requests", R"({"ok":false,"error":"Too many pairing attempts."})", origin);
      closesocket(sock);
      return;
    }
    pairTimestampsMs_.push_back(nowMs);

    if (activePairingCode_.empty() || nowMs > pairingExpiresAtMs_) {
      activePairingCode_.clear();
      sendHttpResponse(sock, 401, "Unauthorized", R"({"ok":false,"error":"Pairing code expired or not active."})", origin);
      closesocket(sock);
      return;
    }
    ++pairingAttempts_;
    if (pairingAttempts_ > 5) {
      activePairingCode_.clear();
      sendHttpResponse(sock, 429, "Too Many Requests", R"({"ok":false,"error":"Too many attempts. Click Pair again."})", origin);
      closesocket(sock);
      return;
    }
    if (!timingSafeEqual(code, activePairingCode_)) {
      sendHttpResponse(sock, 401, "Unauthorized", R"({"ok":false,"error":"Invalid pairing code."})", origin);
      closesocket(sock);
      return;
    }

    activePairingCode_.clear();
    pairingExpiresAtMs_ = 0;
    bridgeToken_ = generateHexToken32();
    pairedExtensionId_ = !originExtId.empty() ? originExtId : toLowerAscii(extIdField.substr(0, 64));
    if (pairedExtensionId_.empty()) pairedExtensionId_ = "paired";
    lastBrowserName_ = browserName.substr(0, 48);
    disconnectedFlag_ = false;
    lastHeartbeatMs_ = nowMs;
    authChanged_ = true;

    std::ostringstream resp;
    resp << R"({"ok":true,"bridgeToken":")" << jsonEscape(bridgeToken_) << R"(","port":)" << boundPort_ << "}";
    sendHttpResponse(sock, 200, "OK", resp.str(), origin);
    closesocket(sock);
    return;
  }

  // All operational endpoints require valid X-Ponpon-Token + matching pinned extension ID
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!timingSafeEqual(suppliedToken, bridgeToken_)) {
      sendHttpResponse(sock, 401, "Unauthorized", R"({"ok":false,"error":"Unauthorized extension token."})", origin);
      closesocket(sock);
      return;
    }
    if (!pairedExtensionId_.empty() && pairedExtensionId_ != "paired" && !originExtId.empty() && pairedExtensionId_ != originExtId) {
      sendHttpResponse(sock, 403, "Forbidden", R"({"ok":false,"error":"Extension ID mismatch."})", origin);
      closesocket(sock);
      return;
    }
  }

  if (method == "GET" && path == "/api/status") {
    sendHttpResponse(sock, 200, "OK", R"({"ok":true})", origin);
    closesocket(sock);
    return;
  }

  if (method == "POST" && path == "/api/presence") {
    bool focused = false;
    bool minimized = false;
    int64_t tabId = -1;
    std::string urlOrHost, browserName;
    jsonGetBool(body, "browserFocused", focused);
    jsonGetBool(body, "windowMinimized", minimized);
    jsonGetInt64(body, "tabId", tabId);
    jsonGetString(body, "urlOrHost", urlOrHost);
    jsonGetString(body, "browserName", browserName);

    std::string closeJson = "null";
    {
      std::lock_guard<std::mutex> lock(mutex_);
      lastHeartbeatMs_ = nowMs;
      disconnectedFlag_ = false;
      if (!browserName.empty()) {
        lastBrowserName_ = browserName.substr(0, 48);
      }
      BrowserPresence bp{};
      bp.extensionConnected = true;
      bp.browserFocused = focused && !minimized;
      bp.windowMinimized = minimized;
      bp.tabId = bp.browserFocused ? tabId : -1;
      bp.browserName = lastBrowserName_;
      // Extract only domain immediately — full URL never stored
      if (bp.browserFocused && !urlOrHost.empty()) {
        const ParsedDomainResult pd = parseDomainInput(urlOrHost);
        bp.rawDomainOrUrl = pd.valid ? pd.exactHost : std::string{};
      }
      bp.updatedAtMs = nowMs;
      latest_ = bp;

      if (!pendingCloses_.empty()) {
        const PendingClose pc = pendingCloses_.front();
        pendingCloses_.erase(pendingCloses_.begin());
        std::ostringstream cs;
        cs << R"({"tabId":)" << pc.tabId << R"(,"domain":")" << jsonEscape(pc.domain) << R"("})";
        closeJson = cs.str();
      }
    }

    const bool fp = fastPoll_.load();
    sendHttpResponse(
        sock,
        200,
        "OK",
        std::string(R"({"ok":true,"fastPoll":)") + (fp ? "true" : "false") + R"(,"closeTab":)" + closeJson + "}",
        origin);
    closesocket(sock);
    return;
  }

  if (method == "POST" && path == "/api/close-result") {
    int64_t tabId = -1;
    std::string domain;
    bool closed = false;
    jsonGetInt64(body, "tabId", tabId);
    jsonGetString(body, "domain", domain);
    jsonGetBool(body, "closed", closed);
    if (!domain.empty()) {
      std::lock_guard<std::mutex> lock(mutex_);
      closeOutcomes_.push_back({tabId, domain, closed});
    }
    sendHttpResponse(sock, 200, "OK", R"({"ok":true})", origin);
    closesocket(sock);
    return;
  }

  if (method == "POST" && path == "/api/disconnect") {
    std::lock_guard<std::mutex> lock(mutex_);
    disconnectedFlag_ = true;
    lastHeartbeatMs_ = 0;
    pendingCloses_.clear();
    latest_ = BrowserPresence{};
    sendHttpResponse(sock, 200, "OK", R"({"ok":true})", origin);
    closesocket(sock);
    return;
  }

  sendHttpResponse(sock, 404, "Not Found", R"({"ok":false,"error":"Not found."})", origin);
  closesocket(sock);
}

void ExtensionBridge::workerLoop() {
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    running_.store(false);
    return;
  }

  SOCKET listenSock = INVALID_SOCKET;
  int portBound = 0;
  for (int port = kPortStart; port <= kPortEnd; ++port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) continue;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0 && listen(s, 8) == 0) {
      listenSock = s;
      portBound = port;
      break;
    }
    closesocket(s);
  }

  if (listenSock == INVALID_SOCKET) {
    WSACleanup();
    running_.store(false);
    return;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    boundPort_ = portBound;
  }

  while (running_.load()) {
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(listenSock, &readSet);
    timeval tv{0, 150000}; // 150ms
    const int ready = select(0, &readSet, nullptr, nullptr, &tv);
    if (ready > 0 && FD_ISSET(listenSock, &readSet)) {
      SOCKET client = accept(listenSock, nullptr, nullptr);
      if (client != INVALID_SOCKET) {
        handleClient(static_cast<uintptr_t>(client));
      }
    }
  }

  closesocket(listenSock);
  WSACleanup();
}

} // namespace ponpon
