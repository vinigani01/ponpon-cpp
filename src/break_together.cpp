#include "break_together.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace ponpon {
namespace {

int clampInt(int v, int lo, int hi) {
  return std::max(lo, std::min(hi, v));
}

float clampfLocal(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

std::string sanitizeSingleLine(const std::string& raw, size_t maxBytes) {
  std::string out;
  out.reserve(std::min(raw.size(), maxBytes));
  for (unsigned char ch : raw) {
    if (out.size() >= maxBytes) break;
    if (ch == '\r' || ch == '\n' || ch == '\t' || ch < 0x20u) {
      out.push_back(' ');
    } else {
      out.push_back(static_cast<char>(ch));
    }
  }
  return out;
}

bool parseInt64(const std::string& s, int64_t& out) {
  if (s.empty()) return false;
  char* endPtr = nullptr;
  const long long v = std::strtoll(s.c_str(), &endPtr, 10);
  if (endPtr == s.c_str() || *endPtr != '\0') return false;
  out = static_cast<int64_t>(v);
  return true;
}

bool parseBool(const std::string& s) {
  return s == "1" || s == "true" || s == "TRUE";
}

const char* phaseToString(BreakPhase phase) {
  switch (phase) {
    case BreakPhase::Focus: return "focus";
    case BreakPhase::FocusComplete: return "focus_complete";
    case BreakPhase::Break: return "break";
    case BreakPhase::BreakComplete: return "break_complete";
    case BreakPhase::Idle:
    default: return "idle";
  }
}

BreakPhase parsePhase(const std::string& s) {
  if (s == "focus") return BreakPhase::Focus;
  if (s == "focus_complete") return BreakPhase::FocusComplete;
  if (s == "break") return BreakPhase::Break;
  if (s == "break_complete") return BreakPhase::BreakComplete;
  return BreakPhase::Idle;
}

const char* notifKindToString(BreakNotificationKind k) {
  switch (k) {
    case BreakNotificationKind::FocusComplete: return "focus_complete";
    case BreakNotificationKind::BreakStart: return "break_start";
    case BreakNotificationKind::BreakComplete: return "break_complete";
    case BreakNotificationKind::None:
    default: return "none";
  }
}

BreakNotificationKind parseNotifKind(const std::string& s) {
  if (s == "focus_complete") return BreakNotificationKind::FocusComplete;
  if (s == "break_start") return BreakNotificationKind::BreakStart;
  if (s == "break_complete") return BreakNotificationKind::BreakComplete;
  return BreakNotificationKind::None;
}

const char* syncReasonToString(BreakSyncReason r) {
  switch (r) {
    case BreakSyncReason::Wake: return "wake";
    case BreakSyncReason::Restart: return "restart";
    case BreakSyncReason::Normal:
    default: return "normal";
  }
}

BreakSyncReason parseSyncReason(const std::string& s) {
  if (s == "wake") return BreakSyncReason::Wake;
  if (s == "restart") return BreakSyncReason::Restart;
  return BreakSyncReason::Normal;
}

BreakTimerState createIdleState(const BreakTogetherConfig& cfg, int64_t nowMs) {
  BreakTimerState st{};
  st.active = false;
  st.phase = BreakPhase::Idle;
  st.lastTickMs = nowMs;
  st.configSnapshot = sanitizeBreakConfig(cfg);
  return st;
}

} // namespace

BreakTogetherConfig sanitizeBreakConfig(const BreakTogetherConfig& raw) {
  BreakTogetherConfig out = raw;
  out.focusMinutes = clampInt(
      raw.focusMinutes, BreakTogetherConfig::kMinFocusMinutes, BreakTogetherConfig::kMaxFocusMinutes);
  out.breakMinutes = clampInt(
      raw.breakMinutes, BreakTogetherConfig::kMinBreakMinutes, BreakTogetherConfig::kMaxBreakMinutes);
  out.personality = FocusPersonality::Study;
  out.notificationPersistenceSec = 0;
  return out;
}

std::string formatCountdownMmSs(int64_t remainingMs) {
  const int64_t clampedMs = std::max<int64_t>(0, remainingMs);
  const int64_t totalSeconds = (clampedMs + 999) / 1000;
  const int64_t mins = totalSeconds / 60;
  const int64_t secs = totalSeconds % 60;
  char buf[32] = {};
  std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(mins), static_cast<long long>(secs));
  return std::string(buf);
}

const char* breakPhaseShortLabel(BreakPhase phase) {
  switch (phase) {
    case BreakPhase::Focus: return "Focus";
    case BreakPhase::FocusComplete: return "Break Ready";
    case BreakPhase::Break: return "Break";
    case BreakPhase::BreakComplete: return "Focus Ready";
    case BreakPhase::Idle:
    default: return "Ready";
  }
}

const char* focusPersonalityId(FocusPersonality p) {
  switch (p) {
    case FocusPersonality::Quiet: return "quiet";
    case FocusPersonality::Study: return "study";
    case FocusPersonality::Sleepy:
    default: return "sleepy";
  }
}

FocusPersonality parseFocusPersonality(const std::string& /*id*/) {
  return FocusPersonality::Study;
}

BreakTogetherEngine::BreakTogetherEngine(const BreakTogetherConfig& initialConfig)
    : config_(sanitizeBreakConfig(initialConfig)),
      state_(createIdleState(config_, 0)) {}

void BreakTogetherEngine::updateConfig(const BreakTogetherConfig& next) {
  config_ = sanitizeBreakConfig(next);
  state_.configSnapshot = config_;
}

bool BreakTogetherEngine::startFocus(int64_t nowMs, bool forceRestart) {
  if (state_.active && (state_.phase == BreakPhase::Focus || state_.phase == BreakPhase::Break) && !forceRestart) {
    return false;
  }
  const BreakTogetherConfig cfg = config_;
  const int64_t durationMs = static_cast<int64_t>(cfg.focusMinutes) * 60000LL;
  reminderTriggeredKey_.clear();
  state_ = BreakTimerState{};
  state_.active = true;
  state_.phase = BreakPhase::Focus;
  state_.phaseStartMs = nowMs;
  state_.targetEndTimeMs = nowMs + durationMs;
  state_.paused = false;
  state_.lastTickMs = nowMs;
  state_.configSnapshot = cfg;
  return true;
}

bool BreakTogetherEngine::startBreak(int64_t nowMs, bool emitStartNotification, BreakSyncReason reason) {
  const BreakTogetherConfig cfg = config_;
  const int64_t durationMs = static_cast<int64_t>(cfg.breakMinutes) * 60000LL;
  reminderTriggeredKey_.clear();
  state_ = BreakTimerState{};
  state_.active = true;
  state_.phase = BreakPhase::Break;
  state_.phaseStartMs = nowMs;
  state_.targetEndTimeMs = nowMs + durationMs;
  state_.paused = false;
  state_.lastTickMs = nowMs;
  state_.configSnapshot = cfg;

  if (emitStartNotification) {
    state_.hasPendingNotification = true;
    state_.pendingNotification = {};
    state_.pendingNotification.seqId = nextNotifySeq_++;
    state_.pendingNotification.kind = BreakNotificationKind::BreakStart;
    state_.pendingNotification.titleUtf8 = "Break time together!";
    state_.pendingNotification.messageUtf8 =
        "Enjoy a " + std::to_string(cfg.breakMinutes) + "-minute pause with Ponpon.";
    state_.pendingNotification.phaseStartMs = nowMs;
    state_.pendingNotification.createdAtMs = nowMs;
    state_.pendingNotification.reason = reason;
    state_.pendingNotification.persistenceSec = cfg.notificationPersistenceSec;
  }
  return true;
}

bool BreakTogetherEngine::pause(int64_t nowMs) {
  if (!state_.active || state_.paused) return false;
  if (state_.phase != BreakPhase::Focus && state_.phase != BreakPhase::Break) return false;

  syncNow(nowMs, BreakSyncReason::Normal);
  if (state_.phase != BreakPhase::Focus && state_.phase != BreakPhase::Break) return false;

  const int64_t remaining = std::max<int64_t>(0, state_.targetEndTimeMs - nowMs);
  state_.paused = true;
  state_.pausedAtMs = nowMs;
  state_.remainingMsWhenPaused = remaining;
  state_.lastTickMs = nowMs;
  return true;
}

bool BreakTogetherEngine::resume(int64_t nowMs) {
  if (!state_.active || !state_.paused) return false;
  if (state_.phase != BreakPhase::Focus && state_.phase != BreakPhase::Break) return false;

  const int64_t remaining = std::max<int64_t>(1000, state_.remainingMsWhenPaused);
  state_.paused = false;
  state_.pausedAtMs = 0;
  state_.targetEndTimeMs = nowMs + remaining;
  state_.remainingMsWhenPaused = 0;
  state_.lastTickMs = nowMs;
  return true;
}

BreakPhase BreakTogetherEngine::skipPhase(int64_t nowMs) {
  if (!state_.active || state_.phase == BreakPhase::Idle) {
    startFocus(nowMs, true);
    return state_.phase;
  }
  if (state_.phase == BreakPhase::Focus || state_.phase == BreakPhase::FocusComplete) {
    startBreak(nowMs, true, BreakSyncReason::Normal);
  } else {
    startFocus(nowMs, true);
  }
  return state_.phase;
}

void BreakTogetherEngine::endSession(int64_t nowMs) {
  reminderTriggeredKey_.clear();
  state_ = createIdleState(config_, nowMs);
}

void BreakTogetherEngine::dismissNotification() {
  state_.hasPendingNotification = false;
  state_.pendingNotification = {};
}

BreakEngineSnapshot BreakTogetherEngine::syncNow(int64_t nowMs, BreakSyncReason reason) {
  state_.lastTickMs = nowMs;
  if (!state_.active || state_.phase == BreakPhase::Idle || state_.paused) {
    return getSnapshot(nowMs);
  }

  if (state_.phase == BreakPhase::Focus && state_.targetEndTimeMs > 0 && nowMs >= state_.targetEndTimeMs) {
    if (state_.configSnapshot.autoStartBreak && reason == BreakSyncReason::Normal) {
      startBreak(nowMs, true, reason);
    } else {
      transitionToCompletion(BreakPhase::FocusComplete, nowMs, reason);
    }
  } else if (state_.phase == BreakPhase::Break && state_.targetEndTimeMs > 0 && nowMs >= state_.targetEndTimeMs) {
    if (state_.configSnapshot.autoStartNextFocus && reason == BreakSyncReason::Normal) {
      startFocus(nowMs, true);
    } else {
      transitionToCompletion(BreakPhase::BreakComplete, nowMs, reason);
    }
  }

  return getSnapshot(nowMs);
}

void BreakTogetherEngine::transitionToCompletion(
    BreakPhase completedPhase,
    int64_t nowMs,
    BreakSyncReason reason) {
  const int64_t startMs = (state_.phaseStartMs > 0) ? state_.phaseStartMs : nowMs;
  const std::string dedupeKey = std::string(phaseToString(completedPhase)) + ":" + std::to_string(startMs);
  const bool alreadyNotified = (state_.lastNotifiedKey == dedupeKey);

  state_.phase = completedPhase;
  state_.paused = false;
  state_.pausedAtMs = 0;
  state_.remainingMsWhenPaused = 0;
  state_.targetEndTimeMs = nowMs;

  if (!alreadyNotified) {
    state_.lastNotifiedKey = dedupeKey;
    const BreakTogetherConfig& cfg = state_.configSnapshot;
    state_.hasPendingNotification = true;
    state_.pendingNotification = {};
    state_.pendingNotification.seqId = nextNotifySeq_++;
    state_.pendingNotification.phaseStartMs = startMs;
    state_.pendingNotification.createdAtMs = nowMs;
    state_.pendingNotification.reason = reason;
    state_.pendingNotification.persistenceSec = cfg.notificationPersistenceSec;

    if (completedPhase == BreakPhase::FocusComplete) {
      state_.pendingNotification.kind = BreakNotificationKind::FocusComplete;
      state_.pendingNotification.titleUtf8 = "Focus session complete! Break time!";
      if (reason == BreakSyncReason::Wake) {
        state_.pendingNotification.messageUtf8 =
            "Your focus session finished while Windows was asleep. Ready for your break?";
      } else if (reason == BreakSyncReason::Restart) {
        state_.pendingNotification.messageUtf8 =
            "Your saved focus session finished while away. Ready for your break?";
      } else {
        state_.pendingNotification.messageUtf8 =
            "Nice work! Take a " + std::to_string(cfg.breakMinutes) + "-minute break with Ponpon.";
      }
    } else {
      state_.pendingNotification.kind = BreakNotificationKind::BreakComplete;
      state_.pendingNotification.titleUtf8 = "Ready to focus together?";
      if (reason == BreakSyncReason::Wake) {
        state_.pendingNotification.messageUtf8 =
            "Your break finished while Windows was asleep. Start focusing when ready.";
      } else if (reason == BreakSyncReason::Restart) {
        state_.pendingNotification.messageUtf8 =
            "Your saved break finished while away. Start focusing when ready.";
      } else {
        state_.pendingNotification.messageUtf8 =
            "Ponpon is ready to settle in for a " + std::to_string(cfg.focusMinutes) + "-minute focus session.";
      }
    }
  }
}

BreakEngineSnapshot BreakTogetherEngine::getSnapshot(int64_t nowMs) const {
  const BreakTogetherConfig& cfg = state_.active ? state_.configSnapshot : config_;
  const int durationMinutes =
      (state_.phase == BreakPhase::Break || state_.phase == BreakPhase::BreakComplete)
          ? cfg.breakMinutes
          : cfg.focusMinutes;
  const int64_t totalDurationMs = std::max<int64_t>(60000LL, static_cast<int64_t>(durationMinutes) * 60000LL);

  int64_t remainingMs = totalDurationMs;
  if (!state_.active || state_.phase == BreakPhase::Idle) {
    remainingMs = static_cast<int64_t>(config_.focusMinutes) * 60000LL;
  } else if (state_.phase == BreakPhase::FocusComplete || state_.phase == BreakPhase::BreakComplete) {
    remainingMs = 0;
  } else if (state_.paused) {
    remainingMs = std::max<int64_t>(0, state_.remainingMsWhenPaused);
  } else if (state_.targetEndTimeMs > 0) {
    remainingMs = std::max<int64_t>(0, state_.targetEndTimeMs - nowMs);
  }

  float progress01 = 0.0f;
  if (state_.active && (state_.phase == BreakPhase::Focus || state_.phase == BreakPhase::Break)) {
    progress01 = clampfLocal(1.0f - static_cast<float>(remainingMs) / static_cast<float>(totalDurationMs), 0.0f, 1.0f);
  } else if (state_.phase == BreakPhase::FocusComplete || state_.phase == BreakPhase::BreakComplete) {
    progress01 = 1.0f;
  }

  bool reminderDue = false;
  if ((state_.phase == BreakPhase::FocusComplete || state_.phase == BreakPhase::BreakComplete) &&
      state_.targetEndTimeMs > 0 &&
      (nowMs - state_.targetEndTimeMs) >= kReminderDelayMs) {
    const std::string remKey = std::string(phaseToString(state_.phase)) + ":" + std::to_string(state_.phaseStartMs);
    if (reminderTriggeredKey_ != remKey) {
      reminderTriggeredKey_ = remKey;
      reminderDue = true;
    }
  }

  BreakEngineSnapshot snap{};
  snap.active = state_.active;
  snap.phase = state_.phase;
  snap.paused = state_.paused;
  snap.remainingMs = remainingMs;
  snap.totalDurationMs = totalDurationMs;
  snap.progress01 = progress01;
  snap.formattedTime = formatCountdownMmSs(remainingMs);
  snap.config = config_;
  snap.hasPendingNotification = state_.hasPendingNotification;
  snap.pendingNotification = state_.pendingNotification;
  snap.reminderDue = reminderDue;
  return snap;
}

std::string BreakTogetherEngine::serializeToText(int64_t nowMs) const {
  std::ostringstream oss;
  oss << "version=1\n";
  oss << "savedAtMs=" << nowMs << "\n";
  oss << "focusMinutes=" << config_.focusMinutes << "\n";
  oss << "breakMinutes=" << config_.breakMinutes << "\n";
  oss << "autoStartBreak=" << (config_.autoStartBreak ? 1 : 0) << "\n";
  oss << "autoStartNextFocus=" << (config_.autoStartNextFocus ? 1 : 0) << "\n";
  oss << "enableBreakActivities=" << (config_.enableBreakActivities ? 1 : 0) << "\n";
  oss << "personality=" << focusPersonalityId(config_.personality) << "\n";
  oss << "showSignpost=" << (config_.showSignpost ? 1 : 0) << "\n";
  oss << "notificationPersistenceSec=" << config_.notificationPersistenceSec << "\n";

  oss << "active=" << (state_.active ? 1 : 0) << "\n";
  oss << "phase=" << phaseToString(state_.phase) << "\n";
  oss << "phaseStartMs=" << state_.phaseStartMs << "\n";
  oss << "targetEndTimeMs=" << state_.targetEndTimeMs << "\n";
  oss << "paused=" << (state_.paused ? 1 : 0) << "\n";
  oss << "pausedAtMs=" << state_.pausedAtMs << "\n";
  oss << "remainingMsWhenPaused=" << state_.remainingMsWhenPaused << "\n";
  oss << "snapFocusMinutes=" << state_.configSnapshot.focusMinutes << "\n";
  oss << "snapBreakMinutes=" << state_.configSnapshot.breakMinutes << "\n";
  oss << "snapAutoStartBreak=" << (state_.configSnapshot.autoStartBreak ? 1 : 0) << "\n";
  oss << "snapAutoStartNextFocus=" << (state_.configSnapshot.autoStartNextFocus ? 1 : 0) << "\n";
  oss << "snapEnableBreakActivities=" << (state_.configSnapshot.enableBreakActivities ? 1 : 0) << "\n";
  oss << "snapPersonality=" << focusPersonalityId(state_.configSnapshot.personality) << "\n";
  oss << "snapShowSignpost=" << (state_.configSnapshot.showSignpost ? 1 : 0) << "\n";
  oss << "snapNotificationPersistenceSec=" << state_.configSnapshot.notificationPersistenceSec << "\n";
  oss << "lastNotifiedKey=" << sanitizeSingleLine(state_.lastNotifiedKey, 128) << "\n";

  oss << "hasNotif=" << (state_.hasPendingNotification ? 1 : 0) << "\n";
  if (state_.hasPendingNotification) {
    oss << "notifKind=" << notifKindToString(state_.pendingNotification.kind) << "\n";
    oss << "notifTitle=" << sanitizeSingleLine(state_.pendingNotification.titleUtf8, 160) << "\n";
    oss << "notifMessage=" << sanitizeSingleLine(state_.pendingNotification.messageUtf8, 280) << "\n";
    oss << "notifPhaseStartMs=" << state_.pendingNotification.phaseStartMs << "\n";
    oss << "notifCreatedAtMs=" << state_.pendingNotification.createdAtMs << "\n";
    oss << "notifReason=" << syncReasonToString(state_.pendingNotification.reason) << "\n";
    oss << "notifPersistenceSec=" << state_.pendingNotification.persistenceSec << "\n";
  }
  return oss.str();
}

BreakEngineSnapshot BreakTogetherEngine::loadFromText(const std::string& text, int64_t nowMs) {
  BreakTogetherConfig cfg = config_;
  BreakTogetherConfig snapCfg = cfg;
  bool active = false;
  BreakPhase phase = BreakPhase::Idle;
  int64_t phaseStartMs = 0;
  int64_t targetEndTimeMs = 0;
  bool paused = false;
  int64_t pausedAtMs = 0;
  int64_t remainingMsWhenPaused = 0;
  std::string lastNotifiedKey;
  bool hasNotif = false;
  BreakNotificationRecord notif{};

  bool sawSnapFocus = false;
  bool sawSnapBreak = false;

  std::istringstream iss(text);
  std::string line;
  while (std::getline(iss, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    const std::string val = line.substr(eq + 1);

    int64_t num = 0;
    if (key == "focusMinutes" && parseInt64(val, num)) cfg.focusMinutes = static_cast<int>(num);
    else if (key == "breakMinutes" && parseInt64(val, num)) cfg.breakMinutes = static_cast<int>(num);
    else if (key == "autoStartBreak") cfg.autoStartBreak = parseBool(val);
    else if (key == "autoStartNextFocus") cfg.autoStartNextFocus = parseBool(val);
    else if (key == "enableBreakActivities") cfg.enableBreakActivities = parseBool(val);
    else if (key == "personality") cfg.personality = parseFocusPersonality(val);
    else if (key == "showSignpost") cfg.showSignpost = parseBool(val);
    else if (key == "notificationPersistenceSec" && parseInt64(val, num)) cfg.notificationPersistenceSec = static_cast<int>(num);
    else if (key == "active") active = parseBool(val);
    else if (key == "phase") phase = parsePhase(val);
    else if (key == "phaseStartMs" && parseInt64(val, num)) phaseStartMs = num;
    else if (key == "targetEndTimeMs" && parseInt64(val, num)) targetEndTimeMs = num;
    else if (key == "paused") paused = parseBool(val);
    else if (key == "pausedAtMs" && parseInt64(val, num)) pausedAtMs = num;
    else if (key == "remainingMsWhenPaused" && parseInt64(val, num)) remainingMsWhenPaused = std::max<int64_t>(0, num);
    else if (key == "snapFocusMinutes" && parseInt64(val, num)) {
      snapCfg.focusMinutes = static_cast<int>(num);
      sawSnapFocus = true;
    } else if (key == "snapBreakMinutes" && parseInt64(val, num)) {
      snapCfg.breakMinutes = static_cast<int>(num);
      sawSnapBreak = true;
    } else if (key == "snapAutoStartBreak") snapCfg.autoStartBreak = parseBool(val);
    else if (key == "snapAutoStartNextFocus") snapCfg.autoStartNextFocus = parseBool(val);
    else if (key == "snapEnableBreakActivities") snapCfg.enableBreakActivities = parseBool(val);
    else if (key == "snapPersonality") snapCfg.personality = parseFocusPersonality(val);
    else if (key == "snapShowSignpost") snapCfg.showSignpost = parseBool(val);
    else if (key == "snapNotificationPersistenceSec" && parseInt64(val, num)) snapCfg.notificationPersistenceSec = static_cast<int>(num);
    else if (key == "lastNotifiedKey") lastNotifiedKey = sanitizeSingleLine(val, 128);
    else if (key == "hasNotif") hasNotif = parseBool(val);
    else if (key == "notifKind") notif.kind = parseNotifKind(val);
    else if (key == "notifTitle") notif.titleUtf8 = sanitizeSingleLine(val, 160);
    else if (key == "notifMessage") notif.messageUtf8 = sanitizeSingleLine(val, 280);
    else if (key == "notifPhaseStartMs" && parseInt64(val, num)) notif.phaseStartMs = num;
    else if (key == "notifCreatedAtMs" && parseInt64(val, num)) notif.createdAtMs = num;
    else if (key == "notifReason") notif.reason = parseSyncReason(val);
    else if (key == "notifPersistenceSec" && parseInt64(val, num)) notif.persistenceSec = 0;
  }

  config_ = sanitizeBreakConfig(cfg);
  reminderTriggeredKey_.clear();

  if (!active || phase == BreakPhase::Idle) {
    state_ = createIdleState(config_, nowMs);
    return getSnapshot(nowMs);
  }

  if (!sawSnapFocus) snapCfg.focusMinutes = config_.focusMinutes;
  if (!sawSnapBreak) snapCfg.breakMinutes = config_.breakMinutes;
  snapCfg = sanitizeBreakConfig(snapCfg);

  state_ = BreakTimerState{};
  state_.active = true;
  state_.phase = phase;
  state_.paused = paused && (phase == BreakPhase::Focus || phase == BreakPhase::Break);
  state_.phaseStartMs = (phaseStartMs > 0) ? phaseStartMs : nowMs;
  state_.targetEndTimeMs = (targetEndTimeMs > 0) ? targetEndTimeMs : nowMs;
  state_.pausedAtMs = state_.paused ? pausedAtMs : 0;
  state_.remainingMsWhenPaused = state_.paused ? std::max<int64_t>(0, remainingMsWhenPaused) : 0;
  state_.lastTickMs = nowMs;
  state_.configSnapshot = snapCfg;
  state_.lastNotifiedKey = lastNotifiedKey;
  if (hasNotif && notif.kind != BreakNotificationKind::None) {
    notif.seqId = nextNotifySeq_++;
    state_.hasPendingNotification = true;
    state_.pendingNotification = notif;
  }

  return syncNow(nowMs, BreakSyncReason::Restart);
}

// --- SignpostAnchorController ---

void SignpostAnchorController::clampToWorkArea(float floorY, float workWidth, float workHeight, float effScale) {
  const float s = std::max(0.75f, effScale);
  const float marginX = 54.0f * s;
  const float minX = std::min(workWidth * 0.5f, marginX);
  const float maxX = std::max(minX, workWidth - marginX);
  state_.x = clampfLocal(state_.x, minX, maxX);
  state_.y = clampfLocal(floorY, 218.0f * s, std::max(218.0f * s, workHeight));
}

float SignpostAnchorController::chooseBestSideX(
    float petX,
    float workWidth,
    float effScale,
    float houseX,
    bool houseVisible,
    float drawerX,
    bool drawerVisible) const {
  const float s = std::max(0.75f, effScale);
  const float idealGap = 118.0f * s;
  const float marginX = 58.0f * s;

  const float candLeft = clampfLocal(petX - idealGap, marginX, std::max(marginX, workWidth - marginX));
  const float candRight = clampfLocal(petX + idealGap, marginX, std::max(marginX, workWidth - marginX));

  auto scoreCandidate = [&](float cx) -> float {
    float score = 0.0f;
    // Prefer comfortable gap from Ponpon
    const float petDist = std::abs(cx - petX);
    if (petDist < 84.0f * s) score += (84.0f * s - petDist) * 4.0f;
    // Avoid wooden house
    if (houseVisible) {
      const float hd = std::abs(cx - houseX);
      if (hd < 118.0f * s) score += (118.0f * s - hd) * 3.0f;
    }
    // Avoid file drawer
    if (drawerVisible) {
      const float dd = std::abs(cx - drawerX);
      if (dd < 116.0f * s) score += (116.0f * s - dd) * 3.8f;
    }
    // Slight preference for right side of Ponpon when tied (matches Electron default)
    if (cx > petX) score -= 2.0f;
    return score;
  };

  return (scoreCandidate(candRight) <= scoreCandidate(candLeft)) ? candRight : candLeft;
}

void SignpostAnchorController::repositionBesidePet(
    float petX,
    float floorY,
    float workWidth,
    float workHeight,
    float effScale,
    float houseX,
    bool houseVisible,
    float drawerX,
    bool drawerVisible) {
  state_.x = chooseBestSideX(petX, workWidth, effScale, houseX, houseVisible, drawerX, drawerVisible);
  state_.y = floorY;
  clampToWorkArea(floorY, workWidth, workHeight, effScale);
  placed_ = true;
}

void SignpostAnchorController::applyPendingTarget() {
  if (hasPendingTarget_) {
    state_.x = pendingTargetX_;
    state_.y = pendingTargetY_;
    hasPendingTarget_ = false;
    placed_ = true;
  }
  repoPhase_ = SignpostRepositionPhase::FadingIn;
  repoOpacity_ = 0.0f;
  repoLift_ = 10.0f;
  phaseElapsed_ = 0.0f;
}

bool SignpostAnchorController::onManualPetDropCommitted(
    uint32_t sessionId,
    float petX,
    float floorY,
    float workWidth,
    float workHeight,
    float effScale,
    float houseX,
    bool houseVisible,
    float drawerX,
    bool drawerVisible) {
  if (sessionId == 0 || sessionId <= lastDropSessionId_) {
    return false;
  }
  lastDropSessionId_ = sessionId;

  // Do not reveal or reposition when signpost is hidden
  if (!desiredVisible_) {
    return false;
  }

  const float s = std::max(0.75f, effScale);
  const float marginX = 58.0f * s;
  const float dxFromPet = std::abs(state_.x - petX);
  const float dyFromFloor = std::abs(state_.y - floorY);
  const bool inBounds =
      state_.x >= marginX &&
      state_.x <= std::max(marginX, workWidth - marginX) &&
      state_.y >= 218.0f * s &&
      state_.y <= std::max(218.0f * s, workHeight);

  // Already comfortably beside Ponpon -> avoid unnecessary jump
  if (placed_ && dxFromPet >= 74.0f * s && dxFromPet <= 165.0f * s && dyFromFloor <= 28.0f * s && inBounds) {
    return false;
  }

  const float targetX = chooseBestSideX(petX, workWidth, s, houseX, houseVisible, drawerX, drawerVisible);
  const float moveDist = std::hypot(targetX - state_.x, floorY - state_.y);
  if (placed_ && moveDist < 24.0f * s && dxFromPet >= 74.0f * s && inBounds) {
    return false;
  }

  pendingTargetX_ = targetX;
  pendingTargetY_ = clampfLocal(floorY, 218.0f * s, std::max(218.0f * s, workHeight));
  hasPendingTarget_ = true;
  if (repoOpacity_ > 0.04f && placed_) {
    repoPhase_ = SignpostRepositionPhase::FadingOut;
    fadeStartOpacity_ = repoOpacity_;
    phaseElapsed_ = 0.0f;
  } else {
    applyPendingTarget();
  }
  return true;
}

void SignpostAnchorController::setManualX(
    float nextX,
    float floorY,
    float workWidth,
    float workHeight,
    float effScale) {
  repoPhase_ = SignpostRepositionPhase::Idle;
  hasPendingTarget_ = false;
  repoOpacity_ = 1.0f;
  repoLift_ = 0.0f;
  phaseElapsed_ = 0.0f;
  state_.x = nextX;
  state_.y = floorY;
  placed_ = true;
  clampToWorkArea(floorY, workWidth, workHeight, effScale);
}

void SignpostAnchorController::setDesiredVisible(
    bool desired,
    float petX,
    float floorY,
    float workWidth,
    float workHeight,
    float effScale,
    float houseX,
    bool houseVisible,
    float drawerX,
    bool drawerVisible,
    bool immediate) {
  const bool wasDesired = desiredVisible_;
  desiredVisible_ = desired;

  if (desired && (!placed_ || !wasDesired)) {
    repositionBesidePet(petX, floorY, workWidth, workHeight, effScale, houseX, houseVisible, drawerX, drawerVisible);
    repoPhase_ = SignpostRepositionPhase::Idle;
    hasPendingTarget_ = false;
    repoOpacity_ = 1.0f;
    repoLift_ = 0.0f;
    phaseElapsed_ = 0.0f;
  } else if (!desired && !immediate) {
    // Allow smooth fade-out while keeping last coordinates
  }

  if (immediate) {
    state_.visible = desired;
    visOpacity_ = desired ? 1.0f : 0.0f;
    visLift_ = desired ? 0.0f : 10.0f;
    repoPhase_ = SignpostRepositionPhase::Idle;
    hasPendingTarget_ = false;
    repoOpacity_ = 1.0f;
    repoLift_ = 0.0f;
    state_.opacity = visOpacity_;
    state_.liftOffsetPx = visLift_;
    if (!desired) placed_ = false;
  } else if (desired) {
    state_.visible = true;
  }
}

void SignpostAnchorController::onResize(float floorY, float workWidth, float workHeight, float effScale) {
  if (!placed_) return;
  clampToWorkArea(floorY, workWidth, workHeight, effScale);
}

void SignpostAnchorController::step(float rawDt) {
  const float dt = clampfLocal(rawDt, 0.001f, 0.05f);
  constexpr float kRepoFadeOutSec = 0.18f;
  constexpr float kRepoFadeInSec = 0.26f;

  auto easeOutCubic = [](float u) -> float {
    const float inv = 1.0f - u;
    return 1.0f - inv * inv * inv;
  };

  if (desiredVisible_) {
    state_.visible = true;
    const float kIn = 1.0f - std::exp(-12.0f * dt);
    visOpacity_ = clampfLocal(visOpacity_ + (1.0f - visOpacity_) * kIn, 0.0f, 1.0f);
    visLift_ = visLift_ + (0.0f - visLift_) * kIn;
    if (visOpacity_ > 0.996f) {
      visOpacity_ = 1.0f;
      visLift_ = 0.0f;
    }
  } else {
    const float kOut = 1.0f - std::exp(-11.0f * dt);
    visOpacity_ = clampfLocal(visOpacity_ + (0.0f - visOpacity_) * kOut, 0.0f, 1.0f);
    visLift_ = visLift_ + (10.0f - visLift_) * kOut;
    if (visOpacity_ < 0.015f) {
      visOpacity_ = 0.0f;
      visLift_ = 10.0f;
      state_.visible = false;
      placed_ = false;
      repoPhase_ = SignpostRepositionPhase::Idle;
      hasPendingTarget_ = false;
      repoOpacity_ = 1.0f;
      repoLift_ = 0.0f;
    }
  }

  // Smooth reposition fade (disappear at old spot -> appear beside Ponpon)
  if (repoPhase_ == SignpostRepositionPhase::FadingOut) {
    phaseElapsed_ += dt;
    const float u = clampfLocal(phaseElapsed_ / kRepoFadeOutSec, 0.0f, 1.0f);
    const float e = easeOutCubic(u);
    repoOpacity_ = fadeStartOpacity_ * (1.0f - e);
    repoLift_ = 10.0f * e;
    if (u >= 1.0f || repoOpacity_ <= 0.005f) {
      applyPendingTarget();
    }
  } else if (repoPhase_ == SignpostRepositionPhase::FadingIn) {
    phaseElapsed_ += dt;
    const float u = clampfLocal(phaseElapsed_ / kRepoFadeInSec, 0.0f, 1.0f);
    const float e = easeOutCubic(u);
    repoOpacity_ = e;
    repoLift_ = 10.0f * (1.0f - e);
    if (u >= 1.0f) {
      repoOpacity_ = 1.0f;
      repoLift_ = 0.0f;
      repoPhase_ = SignpostRepositionPhase::Idle;
      phaseElapsed_ = 0.0f;
    }
  } else {
    repoOpacity_ = 1.0f;
    repoLift_ = 0.0f;
  }

  state_.opacity = visOpacity_ * repoOpacity_;
  state_.liftOffsetPx = visLift_ + repoLift_;
}

} // namespace ponpon
