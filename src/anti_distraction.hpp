#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ponpon {

enum class SubdomainMode : uint8_t {
  Registrable = 0,
  Exact = 1,
};

enum class InterventionFrequency : uint8_t {
  OncePerDay = 0,
  Periodic = 1,
};

struct ParsedDomainResult {
  bool valid = false;
  bool ignored = false;
  std::string unsupportedReason;
  std::string exactHost;
  std::string registrableDomain;
};

struct AntiDistractionRule {
  std::string id;
  std::string domain;
  SubdomainMode subdomainMode = SubdomainMode::Registrable;
  int dailyLimitSeconds = 1800; // 0 = immediate nudge / countdown
  bool enabled = true;
};

struct AntiDistractionDailyUsage {
  std::string domain;
  std::string dateKey; // YYYY-MM-DD (local date)
  int64_t elapsedMs = 0;
  int64_t limitReachedAtMs = 0;
  int64_t lastInterventionAtMs = 0;
  int interventionsToday = 0;
  bool dismissedForDay = false;
};

struct AntiDistractionSettings {
  bool enabled = true;
  bool autoCloseEnabled = false;     // Opt-in tab auto-close via browser extension tabs.remove(tabId)
  int autoCloseCountdownSec = 10;    // Multiple of 5, clamped 5..60
  InterventionFrequency frequency = InterventionFrequency::Periodic;
  int cooldownMinutes = 5;           // Clamped 1..60
};

struct BrowserPresence {
  bool extensionConnected = false;
  bool browserFocused = false;
  bool windowMinimized = false;
  int64_t tabId = -1;
  std::string browserName;
  std::string rawDomainOrUrl; // Only domain is ever stored by the engine
  int64_t updatedAtMs = 0;
};

struct CloseCountdownState {
  bool active = false;
  bool isTest = false;
  std::string domain;
  int64_t tabId = -1;
  int totalSec = 10;
  int remainingSec = 0;
  float progress01 = 0.0f; // 1.0 -> 0.0
  int64_t startedAtMs = 0;
  int64_t endTimeMs = 0;
  bool kickTriggered = false;
};

struct AntiDistractionEvents {
  bool triggerKickBall = false;
  bool showSpeechMessage = false;
  std::string speechMessage;
  bool requestCloseTab = false;
  int64_t closeTabId = -1;
  std::string closeDomain;
  bool closeWasTest = false;
  bool stateChanged = false; // Settings/rules/usage worth persisting
};

struct AntiDistractionSnapshot {
  AntiDistractionSettings settings{};
  std::string dateKey;
  std::vector<AntiDistractionRule> rules;
  std::map<std::string, AntiDistractionDailyUsage> usageByDomain;
  CloseCountdownState countdown{};
  std::string activeBrowserName;
  std::string activeDomain;
  std::string matchedRuleDomain;
  int64_t activeTabId = -1;
  bool browserFocused = false;
  int monitoredCount = 0;
  int exceededCount = 0;
  int64_t totalTrackedTodayMs = 0;

  // Companion browser extension bridge status (populated by main.cpp from ExtensionBridge)
  bool extensionPaired = false;
  bool extensionConnected = false;
  int bridgePort = 0;
  std::string pairingCode;
  int64_t pairingExpiresAtMs = 0;
};

// Domain parsing & formatting helpers (pure portable C++20)
ParsedDomainResult parseDomainInput(const std::string& rawInput);
std::string normalizeRuleDomain(const std::string& rawInput, SubdomainMode mode = SubdomainMode::Registrable);
std::string formatAllowanceLabel(int seconds);
std::string formatDurationClock(int64_t ms);
std::string localDateKeyFromEpochMs(int64_t epochMs);
int clampCountdownStep5(int seconds);

// Companion-extension Anti-Distraction tracking, nudge, and opt-in auto-close countdown engine.
// Privacy contract: never stores full URLs, paths, query strings, titles, or browsing history.
class AntiDistractionEngine {
 public:
  AntiDistractionEngine();

  bool addOrUpdateRule(
      const std::string& rawDomain,
      int dailyLimitSeconds,
      SubdomainMode mode,
      int64_t nowMs,
      std::string& outError);
  bool removeRule(const std::string& domainOrId);
  bool toggleRuleEnabled(const std::string& domainOrId);
  bool addBonusTime(const std::string& domain, int extraSeconds, int64_t nowMs);
  void updateSettings(const AntiDistractionSettings& next);
  void resetTodayUsage(int64_t nowMs);

  void setBridgeAuth(const std::string& token, const std::string& extensionId);
  const std::string& bridgeToken() const { return bridgeToken_; }
  const std::string& pairedExtensionId() const { return pairedExtensionId_; }

  // Advance wall-clock tracking & countdown state; returns any UI / close actions to execute.
  AntiDistractionEvents tick(const BrowserPresence& presence, int64_t nowMs);

  // Countdown bubble user actions
  AntiDistractionEvents snoozeCountdown(int snoozeSeconds, int64_t nowMs);
  AntiDistractionEvents cancelCountdown(int64_t nowMs);

  // Test preview button (triggers ball-kick nudge + optional countdown bubble safely without closing a real tab)
  AntiDistractionEvents triggerTestNudge(int64_t nowMs);

  // Notify engine that a synchronized ball-screen impact closed the active countdown early.
  void finishCountdownOnImpact();

  // Notify engine of actual tab-close outcome from extension chrome.tabs.remove(tabId).
  AntiDistractionEvents onTabCloseResult(bool closed, const std::string& domain, int64_t nowMs);

  AntiDistractionSnapshot getSnapshot(int64_t nowMs) const;

  std::string serializeToText() const;
  bool loadFromText(const std::string& text, int64_t nowMs);

 private:
  const AntiDistractionRule* matchRule(const ParsedDomainResult& parsed) const;
  AntiDistractionDailyUsage& ensureUsage(const std::string& domain, const std::string& dateKey);
  void ensureDateRollover(int64_t nowMs);
  std::string pickWarningMessage(const std::string& domain, int limitSeconds);
  void clearCountdown();

  AntiDistractionSettings settings_{};
  std::string bridgeToken_;
  std::string pairedExtensionId_;
  std::string dateKey_;
  std::vector<AntiDistractionRule> rules_;
  std::map<std::string, AntiDistractionDailyUsage> usageByDomain_;
  std::map<std::string, int64_t> snoozedUntilMs_;

  CloseCountdownState countdown_{};
  std::string activeBrowserName_;
  std::string activeDomain_;
  std::string matchedRuleDomain_;
  int64_t activeTabId_ = -1;
  bool browserFocused_ = false;
  bool extensionConnected_ = false;

  int64_t lastTickMs_ = 0;
  uint64_t nextRuleSeq_ = 1;
  std::vector<int> recentMsgIndices_;
};

} // namespace ponpon
