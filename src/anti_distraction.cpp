#include "anti_distraction.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <set>
#include <sstream>

namespace ponpon {
namespace {

const std::set<std::string>& multiLabelSuffixes() {
  static const std::set<std::string> kSet = {
      "co.uk", "org.uk", "gov.uk", "ac.uk", "me.uk", "net.uk", "sch.uk", "ltd.uk", "plc.uk",
      "com.au", "net.au", "org.au", "edu.au", "gov.au", "id.au",
      "co.jp", "ne.jp", "or.jp", "ac.jp", "ad.jp", "ed.jp", "go.jp", "gr.jp",
      "com.br", "net.br", "org.br", "gov.br",
      "com.mx", "org.mx", "gob.mx",
      "co.kr", "ne.kr", "or.kr", "re.kr", "pe.kr", "go.kr",
      "com.sg", "org.sg", "edu.sg", "gov.sg", "net.sg",
      "co.in", "net.in", "org.in", "firm.in", "gen.in", "ind.in",
      "com.cn", "net.cn", "org.cn", "gov.cn", "edu.cn",
      "com.tw", "org.tw", "net.tw", "edu.tw",
      "com.hk", "org.hk", "net.hk", "edu.hk",
      "co.nz", "org.nz", "net.nz", "govt.nz",
      "co.za", "org.za", "net.za",
      "com.tr", "org.tr", "net.tr",
      "com.ar", "com.co", "com.pe", "com.pl", "com.ua",
      "co.id", "web.id", "my.id", "com.my", "com.ph", "com.vn",
      "co.th", "or.th", "in.th",
      "co.il", "org.il", "ac.il",
      "com.es", "org.es", "nom.es", "com.pt",
      "co.ke", "com.ng", "com.eg", "com.sa", "co.ae",
      "github.io", "gitlab.io", "pages.dev", "vercel.app", "netlify.app",
      "blogspot.com", "herokuapp.com", "onrender.com", "azurewebsites.net", "fly.dev",
  };
  return kSet;
}

const std::set<std::string>& unsupportedSchemes() {
  static const std::set<std::string> kSet = {
      "chrome:", "edge:", "about:", "chrome-extension:", "extension:",
      "moz-extension:", "safari-extension:", "file:", "view-source:",
      "devtools:", "data:", "javascript:", "blob:", "brave:", "opera:",
      "vivaldi:", "arc:", "zen:",
  };
  return kSet;
}

std::string toLowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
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

std::vector<std::string> splitChar(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= s.size()) {
    const size_t pos = s.find(sep, start);
    if (pos == std::string::npos) {
      out.push_back(s.substr(start));
      break;
    }
    out.push_back(s.substr(start, pos - start));
    start = pos + 1;
  }
  return out;
}

std::string joinDots(const std::vector<std::string>& parts, size_t from) {
  std::string out;
  for (size_t i = from; i < parts.size(); ++i) {
    if (i > from) out.push_back('.');
    out += parts[i];
  }
  return out;
}

bool isIpv4OrIpv6(const std::string& host) {
  if (host.find(':') != std::string::npos) return true;
  const auto parts = splitChar(host, '.');
  if (parts.size() == 4) {
    bool allNum = true;
    for (const auto& p : parts) {
      if (p.empty() || p.size() > 3) {
        allNum = false;
        break;
      }
      for (char ch : p) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
          allNum = false;
          break;
        }
      }
      if (!allNum) break;
    }
    if (allNum) return true;
  }
  return false;
}

bool isValidHostnameFormat(const std::string& host) {
  if (host.empty() || host.size() > 253) return false;
  if (host == "localhost") return false;
  if (host.size() > 10 && host.rfind(".localhost") == host.size() - 10) return false;
  if (host.size() > 6 && host.rfind(".local") == host.size() - 6) return false;
  if (isIpv4OrIpv6(host)) return false;

  const auto labels = splitChar(host, '.');
  if (labels.size() < 2) return false;
  for (const auto& label : labels) {
    if (label.empty() || label.size() > 63) return false;
    if (label.front() == '-' || label.back() == '-') return false;
    for (char ch : label) {
      const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
      if (!ok) return false;
    }
  }
  const std::string& tld = labels.back();
  if (tld.size() < 2 || tld.size() > 63) return false;
  if (tld.rfind("xn--", 0) == 0) {
    return tld.size() >= 6;
  }
  if (tld.size() > 24) return false;
  for (char ch : tld) {
    if (!(ch >= 'a' && ch <= 'z')) return false;
  }
  return true;
}

std::string stripLeadingMobileOrWww(const std::string& host) {
  auto labels = splitChar(host, '.');
  std::vector<std::string> clean;
  for (auto& l : labels) {
    if (!l.empty()) clean.push_back(l);
  }
  size_t idx = 0;
  const auto& suffixes = multiLabelSuffixes();
  while (clean.size() - idx > 2) {
    const std::string& first = clean[idx];
    if (first != "www" && first != "m" && first != "mobile") break;
    const std::string rest = joinDots(clean, idx + 1);
    if (suffixes.count(rest) != 0) break;
    ++idx;
  }
  return joinDots(clean, idx);
}

std::string extractRegistrableDomain(const std::string& host) {
  const std::string cleaned = stripLeadingMobileOrWww(toLowerAscii(host));
  auto labels = splitChar(cleaned, '.');
  std::vector<std::string> clean;
  for (auto& l : labels) {
    if (!l.empty()) clean.push_back(l);
  }
  if (clean.size() <= 2) return cleaned;
  const std::string lastTwo = joinDots(clean, clean.size() - 2);
  if (multiLabelSuffixes().count(lastTwo) != 0 && clean.size() >= 3) {
    return joinDots(clean, clean.size() - 3);
  }
  return lastTwo;
}

std::string sanitizeIniValue(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (char ch : s) {
    if (ch == '\r' || ch == '\n' || ch == '|') continue;
    out.push_back(ch);
  }
  return out;
}

bool parseIntSafe(const std::string& s, int& out) {
  try {
    size_t idx = 0;
    const int v = std::stoi(s, &idx);
    if (idx != s.size()) return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

bool parseInt64Safe(const std::string& s, int64_t& out) {
  try {
    size_t idx = 0;
    const int64_t v = std::stoll(s, &idx);
    if (idx != s.size()) return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

} // namespace

int clampCountdownStep5(int seconds) {
  const int rounded = ((seconds + 2) / 5) * 5;
  return std::clamp(rounded, 5, 60);
}

ParsedDomainResult parseDomainInput(const std::string& rawInput) {
  ParsedDomainResult res{};
  const std::string trimmed = trimAscii(rawInput);
  if (trimmed.empty()) {
    res.ignored = true;
    res.unsupportedReason = "empty";
    return res;
  }

  if (trimmed.find(' ') != std::string::npos || trimmed.find('\t') != std::string::npos) {
    res.ignored = true;
    res.unsupportedReason = "search_query";
    return res;
  }

  std::string rest = trimmed;
  const size_t colonPos = trimmed.find(':');
  if (colonPos != std::string::npos && colonPos > 0) {
    bool validScheme = std::isalpha(static_cast<unsigned char>(trimmed[0])) != 0;
    for (size_t i = 1; i < colonPos && validScheme; ++i) {
      const char ch = trimmed[i];
      validScheme = std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '+' || ch == '-' || ch == '.';
    }
    const bool hasSlashAfter = (colonPos + 2 < trimmed.size() && trimmed[colonPos + 1] == '/' && trimmed[colonPos + 2] == '/');
    const std::string scheme = toLowerAscii(trimmed.substr(0, colonPos + 1));
    if (validScheme && (hasSlashAfter || unsupportedSchemes().count(scheme) != 0)) {
      if (unsupportedSchemes().count(scheme) != 0) {
        res.ignored = true;
        res.unsupportedReason = "internal_scheme";
        return res;
      }
      if (scheme != "http:" && scheme != "https:") {
        res.ignored = true;
        res.unsupportedReason = "unsupported_scheme";
        return res;
      }
      rest = trimmed.substr(colonPos + 3);
    }
  }

  const size_t cutPos = rest.find_first_of("/?#\\");
  std::string authority = (cutPos == std::string::npos) ? rest : rest.substr(0, cutPos);
  const size_t atPos = authority.rfind('@');
  if (atPos != std::string::npos) {
    authority = authority.substr(atPos + 1);
  }
  const size_t portPos = authority.find(':');
  if (portPos != std::string::npos) {
    authority = authority.substr(0, portPos);
  }

  std::string hostname = toLowerAscii(trimAscii(authority));
  while (!hostname.empty() && hostname.back() == '.') {
    hostname.pop_back();
  }

  if (!isValidHostnameFormat(hostname)) {
    const bool isLocal = (hostname == "localhost" || isIpv4OrIpv6(hostname));
    res.ignored = isLocal;
    res.unsupportedReason = isLocal ? "local_or_ip" : "invalid_domain";
    return res;
  }

  res.valid = true;
  res.exactHost = stripLeadingMobileOrWww(hostname);
  res.registrableDomain = extractRegistrableDomain(res.exactHost);
  return res;
}

std::string normalizeRuleDomain(const std::string& rawInput, SubdomainMode mode) {
  const ParsedDomainResult parsed = parseDomainInput(rawInput);
  if (!parsed.valid) return {};
  return (mode == SubdomainMode::Exact) ? parsed.exactHost : parsed.registrableDomain;
}

std::string formatAllowanceLabel(int seconds) {
  const int s = std::max(0, seconds);
  const int hours = s / 3600;
  const int mins = (s % 3600) / 60;
  if (hours > 0 && mins > 0) return std::to_string(hours) + "h " + std::to_string(mins) + "m";
  if (hours > 0) return std::to_string(hours) + "h";
  if (mins > 0) return std::to_string(mins) + "m";
  return "0m";
}

std::string formatDurationClock(int64_t ms) {
  const int64_t totalSec = std::max<int64_t>(0, ms / 1000);
  const int64_t hours = totalSec / 3600;
  const int64_t mins = (totalSec % 3600) / 60;
  const int64_t secs = totalSec % 60;
  char buf[48] = {};
  if (hours > 0) {
    std::snprintf(buf, sizeof(buf), "%lldh %02lldm", static_cast<long long>(hours), static_cast<long long>(mins));
  } else if (mins > 0) {
    std::snprintf(buf, sizeof(buf), "%lldm %02llds", static_cast<long long>(mins), static_cast<long long>(secs));
  } else {
    std::snprintf(buf, sizeof(buf), "%llds", static_cast<long long>(secs));
  }
  return buf;
}

std::string localDateKeyFromEpochMs(int64_t epochMs) {
  const std::time_t tt = static_cast<std::time_t>(epochMs / 1000);
  std::tm localTm{};
#ifdef _WIN32
  localtime_s(&localTm, &tt);
#else
  localtime_r(&tt, &localTm);
#endif
  char buf[48] = {};
  std::snprintf(
      buf,
      sizeof(buf),
      "%04d-%02d-%02d",
      localTm.tm_year + 1900,
      localTm.tm_mon + 1,
      localTm.tm_mday);
  return buf;
}

AntiDistractionEngine::AntiDistractionEngine() {
  settings_.enabled = true;
  settings_.autoCloseEnabled = false;
  settings_.autoCloseCountdownSec = 10;
  settings_.frequency = InterventionFrequency::Periodic;
  settings_.cooldownMinutes = 5;
}

void AntiDistractionEngine::ensureDateRollover(int64_t nowMs) {
  const std::string today = localDateKeyFromEpochMs(nowMs);
  if (dateKey_.empty()) {
    dateKey_ = today;
    return;
  }
  if (today != dateKey_) {
    dateKey_ = today;
    usageByDomain_.clear();
    snoozedUntilMs_.clear();
    clearCountdown();
  }
}

AntiDistractionDailyUsage& AntiDistractionEngine::ensureUsage(const std::string& domain, const std::string& dateKey) {
  auto it = usageByDomain_.find(domain);
  if (it == usageByDomain_.end() || it->second.dateKey != dateKey) {
    AntiDistractionDailyUsage fresh{};
    fresh.domain = domain;
    fresh.dateKey = dateKey;
    it = usageByDomain_.insert_or_assign(domain, std::move(fresh)).first;
  }
  return it->second;
}

const AntiDistractionRule* AntiDistractionEngine::matchRule(const ParsedDomainResult& parsed) const {
  if (!parsed.valid) return nullptr;
  for (const auto& r : rules_) {
    if (!r.enabled) continue;
    if (r.domain == parsed.exactHost) return &r;
  }
  for (const auto& r : rules_) {
    if (!r.enabled) continue;
    if (r.subdomainMode == SubdomainMode::Registrable && r.domain == parsed.registrableDomain) return &r;
  }
  return nullptr;
}

bool AntiDistractionEngine::addOrUpdateRule(
    const std::string& rawDomain,
    int dailyLimitSeconds,
    SubdomainMode mode,
    int64_t nowMs,
    std::string& outError) {
  const std::string norm = normalizeRuleDomain(rawDomain, mode);
  if (norm.empty()) {
    outError = "Enter a valid site like youtube.com";
    return false;
  }
  const int clampedLimit = std::clamp(dailyLimitSeconds, 0, 24 * 3600);
  ensureDateRollover(nowMs);

  for (auto& r : rules_) {
    if (r.domain == norm) {
      r.dailyLimitSeconds = clampedLimit;
      r.subdomainMode = mode;
      r.enabled = true;
      auto uIt = usageByDomain_.find(norm);
      if (uIt != usageByDomain_.end() && uIt->second.elapsedMs < static_cast<int64_t>(clampedLimit) * 1000) {
        uIt->second.dismissedForDay = false;
        uIt->second.limitReachedAtMs = 0;
      }
      outError.clear();
      return true;
    }
  }

  AntiDistractionRule rule{};
  rule.id = "r" + std::to_string(nextRuleSeq_++);
  rule.domain = norm;
  rule.subdomainMode = mode;
  rule.dailyLimitSeconds = clampedLimit;
  rule.enabled = true;
  rules_.push_back(std::move(rule));
  ensureUsage(norm, dateKey_);
  outError.clear();
  return true;
}

bool AntiDistractionEngine::removeRule(const std::string& domainOrId) {
  for (auto it = rules_.begin(); it != rules_.end(); ++it) {
    if (it->id == domainOrId || it->domain == domainOrId) {
      if (countdown_.active && !countdown_.isTest && countdown_.domain == it->domain) {
        clearCountdown();
      }
      snoozedUntilMs_.erase(it->domain);
      rules_.erase(it);
      return true;
    }
  }
  return false;
}

bool AntiDistractionEngine::toggleRuleEnabled(const std::string& domainOrId) {
  for (auto& r : rules_) {
    if (r.id == domainOrId || r.domain == domainOrId) {
      r.enabled = !r.enabled;
      if (!r.enabled && countdown_.active && !countdown_.isTest && countdown_.domain == r.domain) {
        clearCountdown();
      }
      return true;
    }
  }
  return false;
}

bool AntiDistractionEngine::addBonusTime(const std::string& domain, int extraSeconds, int64_t nowMs) {
  if (extraSeconds <= 0) return false;
  ensureDateRollover(nowMs);
  for (auto& r : rules_) {
    if (r.domain == domain) {
      r.dailyLimitSeconds = std::clamp(r.dailyLimitSeconds + extraSeconds, 0, 24 * 3600);
      auto uIt = usageByDomain_.find(domain);
      if (uIt != usageByDomain_.end()) {
        uIt->second.dismissedForDay = false;
      }
      if (countdown_.active && !countdown_.isTest && countdown_.domain == domain) {
        clearCountdown();
      }
      return true;
    }
  }
  return false;
}

void AntiDistractionEngine::updateSettings(const AntiDistractionSettings& next) {
  settings_.enabled = next.enabled;
  settings_.autoCloseEnabled = next.autoCloseEnabled;
  settings_.autoCloseCountdownSec = clampCountdownStep5(next.autoCloseCountdownSec);
  settings_.frequency = next.frequency;
  settings_.cooldownMinutes = std::clamp(next.cooldownMinutes, 1, 60);
  if (!settings_.enabled || !settings_.autoCloseEnabled) {
    if (countdown_.active && !countdown_.isTest) {
      clearCountdown();
    }
  }
}

void AntiDistractionEngine::resetTodayUsage(int64_t nowMs) {
  dateKey_ = localDateKeyFromEpochMs(nowMs);
  usageByDomain_.clear();
  snoozedUntilMs_.clear();
  clearCountdown();
}

void AntiDistractionEngine::setBridgeAuth(const std::string& token, const std::string& extensionId) {
  bridgeToken_ = token;
  pairedExtensionId_ = extensionId;
}

void AntiDistractionEngine::clearCountdown() {
  countdown_ = CloseCountdownState{};
}

std::string AntiDistractionEngine::pickWarningMessage(const std::string& domain, int limitSeconds) {
  std::vector<std::string> pool;
  if (limitSeconds <= 0) {
    pool = {
        "Heads up! " + domain + " is on your instant-nudge list.",
        "Boop! You opened " + domain + " — ready to refocus?",
        "Tiny ball pass! Let's hop off " + domain + "!",
        "Squeak! " + domain + " is set to 0m today!",
    };
  } else {
    const std::string lim = formatAllowanceLabel(limitSeconds);
    pool = {
        "Hit your " + lim + " goal on " + domain + " today!",
        "Boop! Your " + lim + " on " + domain + " is up!",
        "Special delivery! " + domain + " passed " + lim + " today.",
        "Squeak! Time to step back from " + domain + " (" + lim + ")!",
    };
    if (domain == "youtube.com" || domain == "twitch.tv" || domain == "tiktok.com" ||
        domain == "netflix.com" || domain == "bilibili.com") {
      pool.push_back("Easy to get cozy on " + domain + "! Past " + lim + " today.");
    } else if (domain == "reddit.com" || domain == "x.com" || domain == "twitter.com" ||
               domain == "instagram.com" || domain == "facebook.com") {
      pool.push_back("Scroll check! You spent " + lim + " on " + domain + " today.");
    }
  }

  std::vector<int> avail;
  for (int i = 0; i < static_cast<int>(pool.size()); ++i) {
    if (std::find(recentMsgIndices_.begin(), recentMsgIndices_.end(), i) == recentMsgIndices_.end()) {
      avail.push_back(i);
    }
  }
  const int chosen = !avail.empty() ? avail[static_cast<size_t>(recentMsgIndices_.size() % avail.size())] : 0;
  recentMsgIndices_.push_back(chosen);
  if (recentMsgIndices_.size() > 3) {
    recentMsgIndices_.erase(recentMsgIndices_.begin());
  }
  return pool[static_cast<size_t>(chosen)];
}

AntiDistractionEvents AntiDistractionEngine::tick(const BrowserPresence& presence, int64_t nowMs) {
  AntiDistractionEvents ev{};
  ensureDateRollover(nowMs);

  const int64_t deltaMs = (lastTickMs_ > 0 && nowMs > lastTickMs_)
      ? std::min<int64_t>(nowMs - lastTickMs_, 5000)
      : 0;
  lastTickMs_ = nowMs;

  extensionConnected_ = presence.extensionConnected;
  browserFocused_ = presence.extensionConnected && presence.browserFocused && !presence.windowMinimized;
  activeBrowserName_ = presence.extensionConnected ? presence.browserName : std::string{};
  activeTabId_ = browserFocused_ ? presence.tabId : -1;

  const ParsedDomainResult parsed =
      (browserFocused_ && !presence.rawDomainOrUrl.empty())
          ? parseDomainInput(presence.rawDomainOrUrl)
          : ParsedDomainResult{};
  activeDomain_ = parsed.valid ? parsed.exactHost : std::string{};

  const AntiDistractionRule* rule = (settings_.enabled && parsed.valid) ? matchRule(parsed) : nullptr;
  matchedRuleDomain_ = rule ? rule->domain : std::string{};

  // 1. Handle active countdown bubble first
  if (countdown_.active) {
    if (!countdown_.isTest) {
      const bool leftTarget =
          !settings_.enabled || !settings_.autoCloseEnabled || !browserFocused_ ||
          presence.tabId != countdown_.tabId || matchedRuleDomain_ != countdown_.domain;
      if (leftTarget) {
        clearCountdown();
        ev.showSpeechMessage = true;
        ev.speechMessage = "Nice refocus! Countdown canceled.";
        return ev;
      }
    }

    const int64_t remainMs = countdown_.endTimeMs - nowMs;
    if (!countdown_.kickTriggered && remainMs <= 2700) {
      countdown_.kickTriggered = true;
      ev.triggerKickBall = true;
    }
    if (remainMs <= 0) {
      const bool wasTest = countdown_.isTest;
      const int64_t tabId = countdown_.tabId;
      const std::string dom = countdown_.domain;
      clearCountdown();
      if (wasTest) {
        ev.showSpeechMessage = true;
        ev.speechMessage = "Test complete! (No tab closed)";
      } else {
        ev.requestCloseTab = true;
        ev.closeTabId = tabId;
        ev.closeDomain = dom;
      }
      return ev;
    }

    countdown_.remainingSec = static_cast<int>((remainMs + 999) / 1000);
    const int64_t totalMs = std::max<int64_t>(1000, static_cast<int64_t>(countdown_.totalSec) * 1000);
    countdown_.progress01 = std::clamp(static_cast<float>(remainMs) / static_cast<float>(totalMs), 0.0f, 1.0f);
  }

  // 2. Accumulate daily usage & check limit thresholds
  if (!settings_.enabled || !rule || deltaMs <= 0) {
    return ev;
  }

  AntiDistractionDailyUsage& usage = ensureUsage(rule->domain, dateKey_);
  usage.elapsedMs += deltaMs;

  const int64_t limitMs = static_cast<int64_t>(rule->dailyLimitSeconds) * 1000;
  if (usage.elapsedMs < limitMs) {
    return ev;
  }

  if (usage.limitReachedAtMs == 0) {
    usage.limitReachedAtMs = nowMs;
    ev.stateChanged = true;
  }

  auto snIt = snoozedUntilMs_.find(rule->domain);
  if (snIt != snoozedUntilMs_.end() && nowMs < snIt->second) {
    return ev;
  }

  if (settings_.frequency == InterventionFrequency::OncePerDay) {
    if (usage.dismissedForDay || usage.interventionsToday >= 1) {
      return ev;
    }
  } else {
    const int64_t cooldownMs = static_cast<int64_t>(settings_.cooldownMinutes) * 60 * 1000;
    if (usage.lastInterventionAtMs > 0 && (nowMs - usage.lastInterventionAtMs) < cooldownMs && !settings_.autoCloseEnabled) {
      return ev;
    }
    if (usage.lastInterventionAtMs > 0 && (nowMs - usage.lastInterventionAtMs) < 12000) {
      return ev;
    }
  }

  if (countdown_.active) {
    return ev;
  }

  usage.lastInterventionAtMs = nowMs;
  usage.interventionsToday += 1;
  ev.stateChanged = true;

  if (settings_.autoCloseEnabled && presence.tabId >= 0) {
    const int cdSec = clampCountdownStep5(settings_.autoCloseCountdownSec);
    countdown_.active = true;
    countdown_.isTest = false;
    countdown_.domain = rule->domain;
    countdown_.tabId = presence.tabId;
    countdown_.totalSec = cdSec;
    countdown_.remainingSec = cdSec;
    countdown_.progress01 = 1.0f;
    countdown_.startedAtMs = nowMs;
    countdown_.endTimeMs = nowMs + static_cast<int64_t>(cdSec) * 1000;
    countdown_.kickTriggered = false;
  } else {
    ev.triggerKickBall = true;
    ev.showSpeechMessage = true;
    ev.speechMessage = pickWarningMessage(rule->domain, rule->dailyLimitSeconds);
  }
  return ev;
}

AntiDistractionEvents AntiDistractionEngine::snoozeCountdown(int snoozeSeconds, int64_t nowMs) {
  AntiDistractionEvents ev{};
  if (!countdown_.active) return ev;
  const std::string dom = countdown_.domain;
  const bool wasTest = countdown_.isTest;
  clearCountdown();
  if (!wasTest) {
    snoozedUntilMs_[dom] = nowMs + static_cast<int64_t>(std::max(10, snoozeSeconds)) * 1000;
  }
  ev.showSpeechMessage = true;
  ev.speechMessage = wasTest
      ? "Test snoozed! You're safe~"
      : "Okay, +" + std::to_string(std::max(1, snoozeSeconds / 60)) + "m on " + dom + "!";
  return ev;
}

AntiDistractionEvents AntiDistractionEngine::cancelCountdown(int64_t nowMs) {
  AntiDistractionEvents ev{};
  if (!countdown_.active) return ev;
  const std::string dom = countdown_.domain;
  const bool wasTest = countdown_.isTest;
  clearCountdown();
  if (!wasTest) {
    if (settings_.frequency == InterventionFrequency::OncePerDay) {
      ensureUsage(dom, dateKey_).dismissedForDay = true;
    } else {
      snoozedUntilMs_[dom] = nowMs + static_cast<int64_t>(std::max(1, settings_.cooldownMinutes)) * 60 * 1000;
    }
    ev.stateChanged = true;
  }
  ev.showSpeechMessage = true;
  ev.speechMessage = wasTest ? "Test canceled!" : "Got it, paused for " + dom + ".";
  return ev;
}

AntiDistractionEvents AntiDistractionEngine::triggerTestNudge(int64_t nowMs) {
  AntiDistractionEvents ev{};
  if (settings_.autoCloseEnabled) {
    const int cdSec = clampCountdownStep5(settings_.autoCloseCountdownSec);
    countdown_.active = true;
    countdown_.isTest = true;
    countdown_.domain = !rules_.empty() ? rules_.front().domain : std::string("youtube.com");
    countdown_.tabId = -1;
    countdown_.totalSec = cdSec;
    countdown_.remainingSec = cdSec;
    countdown_.progress01 = 1.0f;
    countdown_.startedAtMs = nowMs;
    countdown_.endTimeMs = nowMs + static_cast<int64_t>(cdSec) * 1000;
    countdown_.kickTriggered = false;
  } else {
    ev.triggerKickBall = true;
    ev.showSpeechMessage = true;
    ev.speechMessage = pickWarningMessage(
        !rules_.empty() ? rules_.front().domain : std::string("youtube.com"),
        !rules_.empty() ? rules_.front().dailyLimitSeconds : 1800);
  }
  return ev;
}

void AntiDistractionEngine::finishCountdownOnImpact() {
  if (countdown_.active) {
    clearCountdown();
  }
}

AntiDistractionEvents AntiDistractionEngine::onTabCloseResult(bool closed, const std::string& domain, int64_t nowMs) {
  AntiDistractionEvents ev{};
  snoozedUntilMs_[domain] = nowMs + 5000;
  ev.showSpeechMessage = true;
  ev.speechMessage = closed
      ? "Closed " + domain + "! Back to focus~"
      : "Tab already changed — stayed safe!";
  return ev;
}

AntiDistractionSnapshot AntiDistractionEngine::getSnapshot(int64_t nowMs) const {
  AntiDistractionSnapshot snap{};
  snap.settings = settings_;
  snap.dateKey = dateKey_.empty() ? localDateKeyFromEpochMs(nowMs) : dateKey_;
  snap.rules = rules_;
  snap.usageByDomain = usageByDomain_;
  snap.countdown = countdown_;
  snap.activeBrowserName = activeBrowserName_;
  snap.activeDomain = activeDomain_;
  snap.matchedRuleDomain = matchedRuleDomain_;
  snap.activeTabId = activeTabId_;
  snap.browserFocused = browserFocused_;
  snap.extensionConnected = extensionConnected_;

  for (const auto& r : rules_) {
    if (!r.enabled) continue;
    ++snap.monitoredCount;
    auto it = usageByDomain_.find(r.domain);
    if (it != usageByDomain_.end() && it->second.dateKey == snap.dateKey) {
      snap.totalTrackedTodayMs += it->second.elapsedMs;
      if (it->second.elapsedMs >= static_cast<int64_t>(r.dailyLimitSeconds) * 1000) {
        ++snap.exceededCount;
      }
    }
  }
  return snap;
}

std::string AntiDistractionEngine::serializeToText() const {
  std::ostringstream oss;
  oss << "version=2\n";
  oss << "enabled=" << (settings_.enabled ? 1 : 0) << "\n";
  oss << "autoCloseEnabled=" << (settings_.autoCloseEnabled ? 1 : 0) << "\n";
  oss << "autoCloseCountdownSec=" << settings_.autoCloseCountdownSec << "\n";
  oss << "frequency=" << (settings_.frequency == InterventionFrequency::OncePerDay ? "once" : "periodic") << "\n";
  oss << "cooldownMinutes=" << settings_.cooldownMinutes << "\n";
  oss << "bridgeToken=" << sanitizeIniValue(bridgeToken_) << "\n";
  oss << "pairedExtensionId=" << sanitizeIniValue(pairedExtensionId_) << "\n";
  oss << "dateKey=" << sanitizeIniValue(dateKey_) << "\n";
  for (const auto& r : rules_) {
    oss << "rule=" << sanitizeIniValue(r.domain) << "|"
        << (r.subdomainMode == SubdomainMode::Exact ? "exact" : "reg") << "|"
        << r.dailyLimitSeconds << "|"
        << (r.enabled ? 1 : 0) << "\n";
  }
  for (const auto& kv : usageByDomain_) {
    const auto& u = kv.second;
    if (u.dateKey != dateKey_) continue;
    oss << "usage=" << sanitizeIniValue(u.domain) << "|"
        << u.elapsedMs << "|"
        << u.limitReachedAtMs << "|"
        << u.lastInterventionAtMs << "|"
        << u.interventionsToday << "|"
        << (u.dismissedForDay ? 1 : 0) << "\n";
  }
  return oss.str();
}

bool AntiDistractionEngine::loadFromText(const std::string& text, int64_t nowMs) {
  const std::string today = localDateKeyFromEpochMs(nowMs);
  AntiDistractionSettings nextSettings = settings_;
  std::string fileDate;
  std::string token;
  std::string extId;
  std::vector<AntiDistractionRule> loadedRules;
  std::map<std::string, AntiDistractionDailyUsage> loadedUsage;

  std::istringstream iss(text);
  std::string line;
  while (std::getline(iss, line)) {
    line = trimAscii(line);
    if (line.empty()) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = trimAscii(line.substr(0, eq));
    const std::string v = trimAscii(line.substr(eq + 1));

    int iv = 0;
    if (k == "enabled" && parseIntSafe(v, iv)) {
      nextSettings.enabled = (iv != 0);
    } else if (k == "autoCloseEnabled" && parseIntSafe(v, iv)) {
      nextSettings.autoCloseEnabled = (iv != 0);
    } else if (k == "autoCloseCountdownSec" && parseIntSafe(v, iv)) {
      nextSettings.autoCloseCountdownSec = clampCountdownStep5(iv);
    } else if (k == "frequency") {
      nextSettings.frequency = (v == "once") ? InterventionFrequency::OncePerDay : InterventionFrequency::Periodic;
    } else if (k == "cooldownMinutes" && parseIntSafe(v, iv)) {
      nextSettings.cooldownMinutes = std::clamp(iv, 1, 60);
    } else if (k == "bridgeToken") {
      token = v;
    } else if (k == "pairedExtensionId") {
      extId = v;
    } else if (k == "dateKey") {
      fileDate = v;
    } else if (k == "rule") {
      const auto p = splitChar(v, '|');
      if (p.size() >= 4) {
        const SubdomainMode mode = (p[1] == "exact") ? SubdomainMode::Exact : SubdomainMode::Registrable;
        const std::string dom = normalizeRuleDomain(p[0], mode);
        int lim = 1800;
        int en = 1;
        if (!dom.empty() && parseIntSafe(p[2], lim) && parseIntSafe(p[3], en)) {
          AntiDistractionRule r{};
          r.id = "r" + std::to_string(nextRuleSeq_++);
          r.domain = dom;
          r.subdomainMode = mode;
          r.dailyLimitSeconds = std::clamp(lim, 0, 24 * 3600);
          r.enabled = (en != 0);
          loadedRules.push_back(std::move(r));
        }
      }
    } else if (k == "usage") {
      const auto p = splitChar(v, '|');
      if (p.size() >= 6) {
        int64_t el = 0, lrt = 0, lit = 0;
        int count = 0, dis = 0;
        if (parseInt64Safe(p[1], el) && parseInt64Safe(p[2], lrt) && parseInt64Safe(p[3], lit) &&
            parseIntSafe(p[4], count) && parseIntSafe(p[5], dis)) {
          AntiDistractionDailyUsage u{};
          u.domain = p[0];
          u.dateKey = today;
          u.elapsedMs = std::max<int64_t>(0, el);
          u.limitReachedAtMs = std::max<int64_t>(0, lrt);
          u.lastInterventionAtMs = std::max<int64_t>(0, lit);
          u.interventionsToday = std::max(0, count);
          u.dismissedForDay = (dis != 0);
          loadedUsage[u.domain] = std::move(u);
        }
      }
    }
  }

  settings_ = nextSettings;
  if (!token.empty()) bridgeToken_ = token;
  if (!extId.empty()) pairedExtensionId_ = extId;
  rules_ = std::move(loadedRules);
  dateKey_ = today;
  usageByDomain_.clear();
  if (fileDate == today) {
    usageByDomain_ = std::move(loadedUsage);
  }
  clearCountdown();
  return true;
}

} // namespace ponpon
