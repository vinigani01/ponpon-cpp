#pragma once

#include <random>

#include "ponpon_config.hpp"

namespace ponpon {

struct EyeUpdateInput {
  float dt = 0.016f;
  HamsterState state = HamsterState::Idle;
  float stateTime = 0.0f;
  float totalTime = 0.0f;
  float petX = 0.0f;
  float petY = 0.0f;
  float petYaw = 0.0f;
  float petScale = 1.0f; // Effective screen scale (userScale * dpiScale)
  float headPosY = 0.558f;
  float headPosZ = 0.042f;
  float cursorX = 0.0f;
  float cursorY = 0.0f;
  bool cursorInsidePet = false;
  float cursorIdleSec = 0.0f;

  // Seed tracking
  bool hasActiveSeed = false;
  float activeSeedX = 0.0f;
  float activeSeedY = 0.0f;
  bool activeSeedDragged = false;
  float activeSeedEatenProgress = 0.0f;
  float seedHandoverProgress = 1.0f;
  FeedingPhase feedingPhase = FeedingPhase::None;
  float feedingPhaseTime = 0.0f;

  // Ball & kick-ball tracking
  float ballX = 0.0f;
  float ballY = 0.0f;
  float ballZ = 0.0f;
  bool ballActive = false;
  BallSessionPhase ballSessionPhase = BallSessionPhase::Idle;
  float ballPhaseTime = 0.0f;
  KickBallPhase kickBallPhase = KickBallPhase::Idle;
  float kickBallPhaseTime = 0.0f;

  float sleepInactivitySec = 0.0f;
  HugAffectionPhase hugPhase = HugAffectionPhase::None;
  float hugPhaseTime = 0.0f;
  bool hugActiveRubbing = false;
  ZoomiesPhase zoomiesPhase = ZoomiesPhase::Idle;
  float zoomiesHeadYaw = 0.0f;
  ZoomiesRecoveryStep zoomiesRecoveryStep = ZoomiesRecoveryStep::Steady;
  float dragVx = 0.0f;
};

struct EyeControlOutput {
  float eyeGazeX = 0.0f;
  float eyeGazeY = 0.0f;
  float eyeOpen = 1.0f;
  float eyeClose = 0.0f;
  float happyEyes = 0.0f;
  float headYawOffset = 0.0f;
  float headPitchOffset = 0.0f;
  float headRollOffset = 0.0f;
  float neckYaw = 0.0f;
  float neckPitch = 0.0f;
  float torsoYaw = 0.0f;
  float torsoPitch = 0.0f;
  float torsoRoll = 0.0f;
  float earReactL = 0.0f;
  float earReactR = 0.0f;
  bool hasRequestedBodyTurnYaw = false;
  float requestedBodyTurnYaw = 0.0f;
  float targetAzimuth = 0.0f;
  AttentionStage attentionStage = AttentionStage::Idle;
  EmotionMood mood = EmotionMood::Calm;
  AttentionKind attention = AttentionKind::None;
};

class EyeBehaviorController {
public:
  void triggerBlink(BlinkKind kind, std::mt19937& rng);
  void triggerStartle();
  void resetReorientDwell();
  void triggerCuriousPerk();

  EyeControlOutput update(const EyeUpdateInput& input, std::mt19937& rng);

private:
  struct BlinkSchedule {
    bool active = false;
    BlinkKind kind = BlinkKind::Normal;
    float elapsed = 0.0f;
    float closeDur = 0.065f;
    float holdDur = 0.025f;
    float openDur = 0.115f;
    bool pendingDouble = false;
    float doubleGap = 0.0f;
    float nextTimer = 3.1f;
  };

  float evaluateBlinkClosure(float dt, EmotionMood mood, std::mt19937& rng);

  float gazeX_ = 0.0f;
  float gazeY_ = 0.0f;
  float headYaw_ = 0.0f;
  float headPitch_ = 0.0f;
  float headRoll_ = 0.0f;
  float neckYaw_ = 0.0f;
  float neckPitch_ = 0.0f;
  float torsoYaw_ = 0.0f;
  float torsoPitch_ = 0.0f;
  float torsoRoll_ = 0.0f;
  float eyeOpenness_ = 1.0f;
  float happyFactor_ = 0.0f;

  float stableCursorX_ = 0.0f;
  float stableCursorY_ = 0.0f;
  bool hasStableCursor_ = false;
  float cursorNoticeSec_ = 0.0f;
  float earPerkPulse_ = 0.0f;
  AttentionKind prevAttention_ = AttentionKind::None;

  float exploreX_ = 0.0f;
  float exploreY_ = 0.0f;
  float exploreRoll_ = 0.0f;
  float exploreTimer_ = 1.2f;
  float watchFocusSec_ = 0.0f;
  float lookAwayTimer_ = 0.0f;
  float lookAwayCooldown_ = 2.5f;
  float lookAwayDirX_ = 0.14f;
  float lookAwayDirY_ = -0.04f;

  float offAxisDwellSec_ = 0.0f;
  float reorientCooldownSec_ = 0.0f;
  int seedSideMode_ = 0;
  int seedSpinSide_ = 1;
  bool seedTurnActive_ = false;
  AttentionStage attentionStage_ = AttentionStage::Idle;

  float ambientTargetX_ = 0.0f;
  float ambientTargetY_ = 0.0f;
  float ambientTimer_ = 2.4f;

  float startleTimer_ = 0.0f;
  BlinkSchedule blink_{};
};

} // namespace ponpon
