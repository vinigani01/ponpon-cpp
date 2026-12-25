#pragma once

#include <cstdint>
#include <string>

namespace ponpon {

enum class FocusPersonality : uint8_t {
  Sleepy = 0,
  Quiet,
  Study
};

enum class BreakPhase : uint8_t {
  Idle = 0,
  Focus,
  FocusComplete,
  Break,
  BreakComplete
};

enum class BreakNotificationKind : uint8_t {
  None = 0,
  FocusComplete,
  BreakStart,
  BreakComplete
};

enum class BreakSyncReason : uint8_t {
  Normal = 0,
  Wake,
  Restart
};

struct BreakTogetherConfig {
  static constexpr int kMinFocusMinutes = 1;
  static constexpr int kMaxFocusMinutes = 120;
  static constexpr int kMinBreakMinutes = 1;
  static constexpr int kMaxBreakMinutes = 60;

  int focusMinutes = 25;
  int breakMinutes = 5;
  bool autoStartBreak = false;
  bool autoStartNextFocus = false;
  bool enableBreakActivities = true;
  FocusPersonality personality = FocusPersonality::Study;
  bool showSignpost = true;
  int notificationPersistenceSec = 0; // 0 = stay until dismissed, else 3..60
};

struct BreakNotificationRecord {
  uint64_t seqId = 0;
  BreakNotificationKind kind = BreakNotificationKind::None;
  std::string titleUtf8;
  std::string messageUtf8;
  int64_t phaseStartMs = 0;
  int64_t createdAtMs = 0;
  BreakSyncReason reason = BreakSyncReason::Normal;
  int persistenceSec = 0;
};

struct BreakTimerState {
  bool active = false;
  BreakPhase phase = BreakPhase::Idle;
  int64_t phaseStartMs = 0;
  int64_t targetEndTimeMs = 0;
  bool paused = false;
  int64_t pausedAtMs = 0;
  int64_t remainingMsWhenPaused = 0;
  int64_t lastTickMs = 0;
  BreakTogetherConfig configSnapshot{};
  std::string lastNotifiedKey;
  bool hasPendingNotification = false;
  BreakNotificationRecord pendingNotification{};
};

struct BreakEngineSnapshot {
  bool active = false;
  BreakPhase phase = BreakPhase::Idle;
  bool paused = false;
  int64_t remainingMs = 0;
  int64_t totalDurationMs = 25 * 60 * 1000LL;
  float progress01 = 0.0f;
  std::string formattedTime = "25:00";
  BreakTogetherConfig config{};
  bool hasPendingNotification = false;
  BreakNotificationRecord pendingNotification{};
  bool reminderDue = false;
};

BreakTogetherConfig sanitizeBreakConfig(const BreakTogetherConfig& raw);
std::string formatCountdownMmSs(int64_t remainingMs);
const char* breakPhaseShortLabel(BreakPhase phase);
const char* focusPersonalityId(FocusPersonality p);
FocusPersonality parseFocusPersonality(const std::string& id);

class BreakTogetherEngine {
 public:
  static constexpr int64_t kReminderDelayMs = 24000;

  explicit BreakTogetherEngine(const BreakTogetherConfig& initialConfig = {});

  const BreakTogetherConfig& config() const { return config_; }
  const BreakTimerState& state() const { return state_; }

  void updateConfig(const BreakTogetherConfig& next);

  bool startFocus(int64_t nowMs, bool forceRestart = false);
  bool startBreak(
      int64_t nowMs,
      bool emitStartNotification = false,
      BreakSyncReason reason = BreakSyncReason::Normal);
  bool pause(int64_t nowMs);
  bool resume(int64_t nowMs);
  BreakPhase skipPhase(int64_t nowMs);
  void endSession(int64_t nowMs);
  void dismissNotification();

  BreakEngineSnapshot syncNow(int64_t nowMs, BreakSyncReason reason = BreakSyncReason::Normal);
  BreakEngineSnapshot getSnapshot(int64_t nowMs) const;

  std::string serializeToText(int64_t nowMs) const;
  BreakEngineSnapshot loadFromText(const std::string& text, int64_t nowMs);

 private:
  void transitionToCompletion(
      BreakPhase completedPhase,
      int64_t nowMs,
      BreakSyncReason reason);

  BreakTogetherConfig config_{};
  BreakTimerState state_{};
  uint64_t nextNotifySeq_ = 1;
  mutable std::string reminderTriggeredKey_;
};

// Stationary wooden signpost anchor controller.
// Matches user choice: "Always stationary beside Ponpon like the file drawer".
// Coordinates are independent of Ponpon's autonomous movement and locked to floorY.
struct SignpostVisualState {
  bool visible = false;
  float x = 500.0f;
  float y = 692.0f;
  float opacity = 0.0f;
  float liftOffsetPx = 0.0f;
};

enum class SignpostRepositionPhase : uint8_t {
  Idle = 0,
  FadingOut,
  FadingIn
};

class SignpostAnchorController {
 public:
  SignpostAnchorController() = default;

  void setDesiredVisible(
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
      bool immediate = false);

  void repositionBesidePet(
      float petX,
      float floorY,
      float workWidth,
      float workHeight,
      float effScale,
      float houseX,
      bool houseVisible,
      float drawerX,
      bool drawerVisible);

  // Authoritative manual pet pickup-and-drop hook (mirrors FileDrawerController).
  // Smoothly fades out at the old spot, moves beside Ponpon, and fades back in.
  bool onManualPetDropCommitted(
      uint32_t sessionId,
      float petX,
      float floorY,
      float workWidth,
      float workHeight,
      float effScale,
      float houseX,
      bool houseVisible,
      float drawerX,
      bool drawerVisible);

  // Manual horizontal drag strictly along the floor line.
  void setManualX(
      float nextX,
      float floorY,
      float workWidth,
      float workHeight,
      float effScale);

  void onResize(
      float floorY,
      float workWidth,
      float workHeight,
      float effScale);

  void step(float rawDt);

  bool isDesiredVisible() const { return desiredVisible_; }
  bool isPlaced() const { return placed_; }
  SignpostRepositionPhase repositionPhase() const { return repoPhase_; }
  const SignpostVisualState& state() const { return state_; }
  float x() const { return state_.x; }
  float y() const { return state_.y; }

 private:
  float chooseBestSideX(
      float petX,
      float workWidth,
      float effScale,
      float houseX,
      bool houseVisible,
      float drawerX,
      bool drawerVisible) const;
  void clampToWorkArea(float floorY, float workWidth, float workHeight, float effScale);
  void applyPendingTarget();

  bool desiredVisible_ = false;
  bool placed_ = false;
  uint32_t lastDropSessionId_ = 0;

  float visOpacity_ = 0.0f;
  float visLift_ = 10.0f;
  float repoOpacity_ = 1.0f;
  float repoLift_ = 0.0f;
  float fadeStartOpacity_ = 1.0f;
  float phaseElapsed_ = 0.0f;
  SignpostRepositionPhase repoPhase_ = SignpostRepositionPhase::Idle;
  bool hasPendingTarget_ = false;
  float pendingTargetX_ = 500.0f;
  float pendingTargetY_ = 692.0f;

  SignpostVisualState state_{};
};

} // namespace ponpon
