#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "anti_distraction.hpp"

namespace ponpon {

struct TabCloseOutcome {
  int64_t tabId = -1;
  std::string domain;
  bool closed = false;
};

struct ExtensionBridgeStatus {
  bool running = false;
  int port = 0;
  bool paired = false;
  bool connected = false;
  std::string browserName;
  std::string pairingCode;
  int64_t pairingExpiresAtMs = 0;
  bool authChanged = false;
  std::string bridgeToken;
  std::string pairedExtensionId;
};

// Lightweight localhost-only (127.0.0.1:47832..47842) HTTP bridge for the Ponpon Companion
// browser extension. Provides atomic tabId-verified tab closing (chrome.tabs.remove(tabId))
// with CSPRNG one-time pairing codes and constant-time token verification.
class ExtensionBridge {
 public:
  ExtensionBridge() = default;
  ~ExtensionBridge();

  ExtensionBridge(const ExtensionBridge&) = delete;
  ExtensionBridge& operator=(const ExtensionBridge&) = delete;

  void start(const std::string& initialToken, const std::string& initialExtensionId);
  void stop();

  void setEnabled(bool enabled);
  void setFastPoll(bool fast);

  // Generates a fresh 8-char XXXX-XXXX pairing code valid for 90s.
  std::string startPairingSession(int64_t nowMs, int64_t& outExpiresAtMs);

  // Revokes existing extension token and requires re-pairing.
  void disconnectAndRevoke();

  // Thread-safe snapshots & command queues for the UI thread.
  BrowserPresence latestPresence(int64_t nowMs) const;
  ExtensionBridgeStatus getStatus(int64_t nowMs);
  void queueCloseTab(int64_t tabId, const std::string& domain);
  std::vector<TabCloseOutcome> popCloseOutcomes();

 private:
  struct PendingClose {
    int64_t tabId = -1;
    std::string domain;
  };

  void workerLoop();
  void handleClient(uintptr_t sockValue);

  std::thread thread_;
  std::atomic<bool> running_{false};
  std::atomic<bool> enabled_{true};
  std::atomic<bool> fastPoll_{false};

  mutable std::mutex mutex_;
  int boundPort_ = 0;
  std::string bridgeToken_;
  std::string pairedExtensionId_;
  bool authChanged_ = false;

  std::string activePairingCode_;
  int64_t pairingExpiresAtMs_ = 0;
  int pairingAttempts_ = 0;

  BrowserPresence latest_{};
  int64_t lastHeartbeatMs_ = 0;
  std::string lastBrowserName_;
  bool disconnectedFlag_ = false;

  std::vector<PendingClose> pendingCloses_;
  std::vector<TabCloseOutcome> closeOutcomes_;
  std::vector<int64_t> pairTimestampsMs_;
};

} // namespace ponpon
