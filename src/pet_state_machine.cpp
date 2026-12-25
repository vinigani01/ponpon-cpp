#include "pet_state_machine.hpp"

#include <algorithm>
#include <cmath>

#include "ponpon_poses.hpp"

namespace ponpon {
namespace {

float nextFloat01(std::mt19937& rng) {
  std::uniform_real_distribution<float> dist(0.0f, 1.0f);
  return dist(rng);
}

constexpr Vec3 rgb255(int r, int g, int b) {
  return {static_cast<float>(r) / 255.0f,
          static_cast<float>(g) / 255.0f,
          static_cast<float>(b) / 255.0f};
}

constexpr Vec3 kColorHeart = rgb255(0xF3, 0x98, 0xA8);
constexpr Vec3 kColorSparkle = rgb255(0xFF, 0xD6, 0x70);
constexpr Vec3 kColorHusk = rgb255(0x4C, 0x46, 0x43);
constexpr Vec3 kColorZzzLight = rgb255(0xF7, 0xF1, 0xEA);
constexpr Vec3 kColorZzzBlue = rgb255(0x9C, 0xC8, 0xEC);
constexpr Vec3 kColorExhaleWarm = rgb255(0xFF, 0xF9, 0xF2);
constexpr Vec3 kColorExhaleBlue = rgb255(0xC9, 0xE4, 0xFB);

constexpr std::array<Vec3, 4> kShavingPalette = {
    rgb255(0xF6, 0xE6, 0xC4),
    rgb255(0xEC, 0xD0, 0x9A),
    rgb255(0xDD, 0xB6, 0x76),
    rgb255(0xC9, 0x98, 0x59),
};

} // namespace

float PonponStateMachine::effScale() const {
  return scale_ * std::max(1.0f, dpiScale_);
}

float PonponStateMachine::computeFloorY() const {
  return height_ - kFloorMarginPx * std::max(1.0f, dpiScale_);
}

void PonponStateMachine::initialize(float width, float height, float dpiScale) {
  width_ = std::max(320.0f, width);
  height_ = std::max(240.0f, height);
  dpiScale_ = std::max(1.0f, dpiScale);
  floorY_ = computeFloorY();

  state_ = HamsterState::Idle;
  stateTime_ = 0.0f;
  stateDuration_ = 3.0f;
  totalTime_ = 0.0f;
  vx_ = 0.0f;
  vy_ = 0.0f;
  yaw_ = 0.0f;
  targetYaw_ = 0.0f;
  tilt_ = 0.0f;
  pitch_ = 0.0f;
  visible_ = true;

  hasMoveTargetX_ = false;
  hugPhase_ = HugAffectionPhase::None;
  petRegion_ = PetRegion::None;
  hasZoomiesOut_ = false;
  hasBallPlayOut_ = false;
  hasKickBallOut_ = false;
  zoomies_.stop();
  sleep_.exitSleep();
  autonomous_.reset(4.5f);
  feeding_.clearAll();
  feedingPhase_ = FeedingPhase::None;
  feedingPhaseTime_ = 0.0f;
  feedingPhaseDuration_ = 0.0f;
  resetSeedTurnTracking();
  ballPlay_.cancelCleanly();
  kickBall_.cancelCleanly(&ball_);
  particleCount_ = 0;

  const float es = effScale();
  x_ = std::round(width_ * 0.52f);
  y_ = floorY_;
  house_.x = std::min(width_ - 110.0f * es, std::round(width_ * 0.72f));
  house_.y = floorY_;
  house_.bounce = 0.0f;
  house_.visible = true;

  ball_ = BallEntity{};
  ball_.x = std::round(width_ * 0.34f);
  ball_.y = floorY_;
  ball_.radiusPx = kBallRadiusPx;

  cursorX_ = x_;
  cursorY_ = y_ - 80.0f * es;
  pose_ = createUprightPose();
  syncSnapshot();
}

void PonponStateMachine::resize(float width, float height, float dpiScale) {
  const float oldFloor = floorY_;
  width_ = std::max(320.0f, width);
  height_ = std::max(240.0f, height);
  dpiScale_ = std::max(1.0f, dpiScale);
  floorY_ = computeFloorY();

  if (std::abs(y_ - oldFloor) < 8.0f * dpiScale_) {
    y_ = floorY_;
  } else {
    y_ = std::min(y_, floorY_);
  }

  const float es = effScale();
  x_ = clampf(x_, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
  house_.y = floorY_;
  house_.x = clampf(house_.x, 80.0f * dpiScale_, width_ - 80.0f * dpiScale_);

  if (!kickBall_.isActive()) {
    ball_.y = std::min(ball_.y, floorY_);
  }
  if (ball_.active &&
      !kickBall_.isActive() &&
      ballPlay_.phase != BallSessionPhase::BallEntering &&
      ballPlay_.phase != BallSessionPhase::BallExiting) {
    ball_.x = clampf(ball_.x, 30.0f * es, width_ - 30.0f * es);
  }
  syncSnapshot();
}

void PonponStateMachine::setScale(float nextScale) {
  scale_ = clampf(nextScale, 0.5f, 2.0f);
  syncSnapshot();
}

void PonponStateMachine::setPosePreference(PosePreference pref) {
  posePref_ = pref;
  if (pref == PosePreference::AlwaysUpright) {
    if (state_ == HamsterState::Walk || state_ == HamsterState::Run ||
        state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
      vx_ = 0.0f;
      hasMoveTargetX_ = false;
      targetYaw_ = 0.0f;
      x_ = clampf(x_, 48.0f * effScale(), width_ - 48.0f * effScale());
      transitionTo(HamsterState::Idle, 2.8f);
    }
  }
}

void PonponStateMachine::restoreToCenter() {
  const float es = effScale();
  visible_ = true;
  x_ = std::round(width_ * 0.5f);
  y_ = floorY_;
  vx_ = 0.0f;
  vy_ = 0.0f;
  house_.x = clampf(std::round(width_ * 0.68f), 90.0f * es, width_ - 90.0f * es);
  house_.y = floorY_;
  house_.visible = true;

  ball_.active = false;
  ball_.dragging = false;
  ball_.vx = 0.0f;
  ball_.vy = 0.0f;
  ball_.x = clampf(std::round(width_ * 0.34f), 30.0f * es, width_ - 30.0f * es);
  ball_.y = floorY_;
  ballPlay_.cancelCleanly();
  hasBallPlayOut_ = false;
  kickBall_.cancelCleanly(&ball_);
  hasKickBallOut_ = false;

  hasMoveTargetX_ = false;
  cancelHugPose(false);
  zoomies_.stop();
  hasZoomiesOut_ = false;
  transitionTo(HamsterState::Idle, 2.8f);
  targetYaw_ = 0.0f;
  syncSnapshot();
}

void PonponStateMachine::setHouseX(float houseX) {
  house_.x = clampf(houseX, 75.0f * dpiScale_, width_ - 75.0f * dpiScale_);
}

void PonponStateMachine::setHouseBounce(float bounce) {
  house_.bounce = clampf(bounce, 0.0f, 1.5f);
}

void PonponStateMachine::setHouseVisible(bool visible) {
  house_.visible = visible;
  if (!visible) {
    house_.bounce = 0.0f;
  }
}

void PonponStateMachine::transitionTo(HamsterState nextState, float durationSec) {
  if (state_ == nextState && nextState != HamsterState::Walk && nextState != HamsterState::Zoomies) {
    return;
  }
  if (state_ == HamsterState::Sleep && nextState != HamsterState::Sleep) {
    sleep_.exitSleep();
  }
  if (state_ == HamsterState::Pet && nextState != HamsterState::Pet &&
      hugPhase_ != HugAffectionPhase::None) {
    cancelHugPose(true);
  }
  if (nextState != HamsterState::Wake) {
    pendingHugAfterWake_ = false;
  }
  if (state_ == HamsterState::Zoomies && nextState != HamsterState::Zoomies) {
    zoomies_.stop();
    hasZoomiesOut_ = false;
    y_ = std::min(y_, floorY_);
  }
  state_ = nextState;
  stateTime_ = 0.0f;
  stateDuration_ = durationSec;
}

void PonponStateMachine::commandFeedSeed(bool spawnNearHouse) {
  if (kickBall_.isActive()) {
    return;
  }
  if (feeding_.hasActiveSeed() || feedingPhase_ != FeedingPhase::None) {
    if (spawnNearHouse && house_.visible) {
      house_.bounce = std::max(house_.bounce, 0.45f);
    }
    return;
  }

  if (state_ != HamsterState::Sleep) {
    sleep_.resetInactivity();
  }

  const float es = effScale();
  const bool nearHouse = spawnNearHouse && house_.visible;
  const float sx = nearHouse
      ? clampf(house_.x - 42.0f * es, 40.0f * es, width_ - 40.0f * es)
      : clampf(x_ + (x_ < width_ * 0.5f ? 110.0f : -110.0f) * es, 40.0f * es, width_ - 40.0f * es);
  const float sy = nearHouse
      ? (house_.y - (18.0f + kHouseDepthOffsetY) * es)
      : (floorY_ - 48.0f * es);
  const float vx = nearHouse ? (-42.0f * es) : 0.0f;
  const float vy = nearHouse ? (-125.0f * es) : (-145.0f * es);

  if (nearHouse) {
    house_.bounce = 1.0f;
  }
  feeding_.spawnSeed(sx, sy, totalTime_, vx, vy, rng_);
  enterFeedingPhase(FeedingPhase::SeedSpawned, 0.35f);
}

bool PonponStateMachine::commandPlayBall() {
  if (kickBall_.isActive() || ballPlay_.isActive()) {
    return false;
  }
  sleep_.resetInactivity();
  if (state_ == HamsterState::Sleep || state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
    sleep_.exitSleep();
    transitionTo(HamsterState::Idle, 1.2f);
  }
  const bool started = ballPlay_.startSession(x_, width_, floorY_, effScale(), ball_, rng_);
  if (started) {
    hasBallPlayOut_ = false;
  }
  return started;
}

bool PonponStateMachine::commandKickBall() {
  if (!visible_ || kickBall_.isActive()) {
    return false;
  }
  if (ballPlay_.isActive()) {
    ballPlay_.cancelCleanly();
    hasBallPlayOut_ = false;
  }
  interruptFeeding(false);
  if (hugPhase_ != HugAffectionPhase::None) {
    cancelHugPose(true);
  }
  sleep_.resetInactivity();
  if (state_ == HamsterState::Sleep || state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
    sleep_.exitSleep();
    transitionTo(HamsterState::Idle, 1.2f);
  }
  if (state_ != HamsterState::Pickup && state_ != HamsterState::Drag && state_ != HamsterState::Fall) {
    vx_ = 0.0f;
    vy_ = 0.0f;
    hasMoveTargetX_ = false;
    y_ = floorY_;
  }
  const bool started = kickBall_.startSession(x_, width_, height_, floorY_, effScale(), ball_, rng_);
  if (started) {
    hasKickBallOut_ = false;
  }
  return started;
}

void PonponStateMachine::commandDismissBall() {
  if (!ball_.active && !ballPlay_.isActive() && !kickBall_.isActive()) return;
  ball_.active = false;
  ball_.dragging = false;
  ball_.vx = 0.0f;
  ball_.vy = 0.0f;
  ballPlay_.cancelCleanly();
  hasBallPlayOut_ = false;
  kickBall_.cancelCleanly(&ball_);
  hasKickBallOut_ = false;
  if (state_ == HamsterState::PlayBall || state_ == HamsterState::KickBall ||
      state_ == HamsterState::Walk || state_ == HamsterState::Run ||
      state_ == HamsterState::Hide || state_ == HamsterState::Peek ||
      state_ == HamsterState::Sniff) {
    vx_ = 0.0f;
    hasMoveTargetX_ = false;
    targetYaw_ = 0.0f;
    transitionTo(HamsterState::LookAround, 1.5f);
  }
}

void PonponStateMachine::commandNap() {
  interruptFeeding(false);
  if (kickBall_.isActive()) {
    kickBall_.cancelCleanly(&ball_);
    hasKickBallOut_ = false;
  }
  if (ballPlay_.isActive()) {
    ballPlay_.cancelCleanly();
    hasBallPlayOut_ = false;
    ball_.active = false;
    ball_.dragging = false;
  }
  hasMoveTargetX_ = false;
  cancelHugPose(false);
  sleep_.enterSleep(true);
  transitionTo(HamsterState::Sleep, 9999.0f);
}

void PonponStateMachine::commandWake() {
  if (state_ == HamsterState::Sleep || state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
    sleep_.exitSleep();
    transitionTo(HamsterState::Wake, 0.8f);
    targetYaw_ = 0.0f;
  } else {
    sleep_.resetInactivity();
    transitionTo(HamsterState::Greet, 1.4f);
    targetYaw_ = 0.0f;
  }
}

void PonponStateMachine::commandZoomies() {
  if (breakActive_ && breakPhase_ == BreakPhase::Focus) {
    return;
  }
  if (state_ == HamsterState::Eat ||
      state_ == HamsterState::Pickup ||
      state_ == HamsterState::Drag ||
      state_ == HamsterState::Fall ||
      FeedingManager::isSeedHeldPhase(feedingPhase_)) {
    return;
  }
  if (kickBall_.isActive()) {
    kickBall_.cancelCleanly(&ball_);
    hasKickBallOut_ = false;
  }
  interruptFeeding(false);
  sleep_.resetInactivity();
  if (state_ == HamsterState::Sleep) {
    sleep_.exitSleep();
  }
  cancelHugPose(false);
  y_ = floorY_;
  vy_ = 0.0f;
  const float es = effScale();
  zoomies_.start(x_, yaw_, width_, es, rng_);
  hasZoomiesOut_ = false;
  transitionTo(HamsterState::Zoomies, zoomies_.totalDuration + 2.5f);
  emitParticle(ParticleKind::Sparkle, x_, y_ - 105.0f * es);
}

void PonponStateMachine::commandHideAtEdge() {
  if (kickBall_.isActive()) {
    kickBall_.cancelCleanly(&ball_);
    hasKickBallOut_ = false;
  }
  sleep_.resetInactivity();
  hideRight_ = (x_ >= width_ * 0.5f);
  transitionTo(HamsterState::Hide, 7.0f);
}

void PonponStateMachine::setBreakTogetherState(
    bool active,
    BreakPhase phase,
    bool paused,
    FocusPersonality personality,
    bool enableBreakActivities) {
  const BreakPhase prevPhase = breakPhase_;
  const FocusPersonality prevPersonality = breakPersonality_;
  breakActive_ = active;
  breakPhase_ = active ? phase : BreakPhase::Idle;
  breakPaused_ = paused;
  breakPersonality_ = personality;
  breakActivitiesEnabled_ = enableBreakActivities;

  if (breakPhase_ == BreakPhase::Focus && !breakPaused_) {
    if (prevPhase != BreakPhase::Focus || prevPersonality != breakPersonality_) {
      studyClockCycleTimer_ = 7.5f;
      studyPageFlipTimer_ = 4.5f;
    }
    if (prevPersonality == FocusPersonality::Sleepy &&
        breakPersonality_ != FocusPersonality::Sleepy &&
        state_ == HamsterState::Sleep) {
      commandWake();
    }
  } else if (prevPhase == BreakPhase::Focus && breakPhase_ != BreakPhase::Focus) {
    if (prevPersonality == FocusPersonality::Sleepy && state_ == HamsterState::Sleep) {
      commandWake();
    }
    breakActivityTimer_ = 2.6f;
  }
}

void PonponStateMachine::triggerBreakReminderNudge() {
  if (state_ == HamsterState::Sleep) {
    commandWake();
  }
  const float es = effScale();
  emitParticle(ParticleKind::Sparkle, x_, y_ - 108.0f * es);
  emitParticle(ParticleKind::Heart, x_ + 10.0f * es, y_ - 118.0f * es);
}

void PonponStateMachine::setFirstArrivalState(bool active, FirstArrivalBehaviorMode mode) {
  const bool wasActive = firstArrivalActive_;
  firstArrivalActive_ = active;
  firstArrivalMode_ = active ? mode : FirstArrivalBehaviorMode::None;
  if (!wasActive && firstArrivalActive_) {
    firstArrivalIdleTimer_ = 1.1f;
    firstArrivalCycleStep_ = 0;
    firstArrivalHoverSec_ = 0.0f;
    firstArrivalContactMovedPx_ = 0.0f;
    firstArrivalLastPx_ = -1.0f;
    firstArrivalLastPy_ = -1.0f;
    firstArrivalLastMoveTime_ = totalTime_;
    firstArrivalMeaningfulContact_ = false;
    sleep_.resetInactivity();
  } else if (!firstArrivalActive_) {
    firstArrivalMeaningfulContact_ = false;
    firstArrivalHoverSec_ = 0.0f;
    firstArrivalContactMovedPx_ = 0.0f;
    firstArrivalLastPx_ = -1.0f;
    firstArrivalLastPy_ = -1.0f;
  }
}

void PonponStateMachine::triggerFirstArrivalNotice() {
  sleep_.resetInactivity();
  eyes_.triggerCuriousPerk();
}

void PonponStateMachine::resetForFactoryReset() {
  scale_ = 1.0f;
  posePref_ = PosePreference::Auto;
  breakActive_ = false;
  breakPhase_ = BreakPhase::Idle;
  breakPaused_ = false;
  breakPersonality_ = FocusPersonality::Study;
  breakActivitiesEnabled_ = true;
  studyPropAmount_ = 0.0f;
  studyClockGlance_ = 0.0f;
  studyPageFlip_ = 0.0f;
  studyClockCycleTimer_ = 8.5f;
  studyPageFlipTimer_ = 5.5f;
  breakActivityTimer_ = 3.5f;
  sleepNestAmount_ = 0.0f;
  sleepNestHoldTimer_ = 0.0f;
  pendingHugAfterWake_ = false;
  activeManualPickup_ = false;
  manualPickupDragged_ = false;
  manualDropPendingLand_ = false;
  firstArrivalActive_ = false;
  firstArrivalMode_ = FirstArrivalBehaviorMode::None;
  firstArrivalIdleTimer_ = 1.4f;
  firstArrivalCycleStep_ = 0;
  firstArrivalHoverSec_ = 0.0f;
  firstArrivalContactMovedPx_ = 0.0f;
  firstArrivalLastPx_ = -1.0f;
  firstArrivalLastPy_ = -1.0f;
  firstArrivalLastMoveTime_ = 0.0f;
  firstArrivalMeaningfulContact_ = false;
  initialize(width_, height_, dpiScale_);
}

bool PonponStateMachine::hitTestSeed(float px, float py) const {
  return feeding_.findSeedAt(px, py, effScale()) != nullptr;
}

bool PonponStateMachine::hitTestBall(float px, float py) const {
  if (!ball_.active || kickBall_.isActive() || ballPlay_.isCommittedToEdgeExit()) {
    return false;
  }
  const float r = ball_.radiusPx * effScale();
  const float dx = px - ball_.x;
  const float dy = py - (ball_.y - r);
  return std::hypot(dx, dy) <= r * 1.7f;
}

void PonponStateMachine::onPointerMove(float px, float py, bool overPet) {
  const float prevX = cursorX_;
  const float prevY = cursorY_;
  const bool pointerMoved = (std::hypot(px - prevX, py - prevY) > 0.5f);

  cursorX_ = px;
  cursorY_ = py;
  cursorInsidePet_ = overPet;

  const float es = effScale();

  // First Arrival meaningful cursor contact detection (matching Electron thresholds)
  if (!overPet) {
    firstArrivalHoverSec_ = 0.0f;
    firstArrivalContactMovedPx_ = 0.0f;
    firstArrivalLastPx_ = -1.0f;
    firstArrivalLastPy_ = -1.0f;
    firstArrivalLastMoveTime_ = totalTime_;
  } else if (firstArrivalActive_) {
    if (firstArrivalLastPx_ >= 0.0f) {
      const float dist = std::hypot(px - firstArrivalLastPx_, py - firstArrivalLastPy_);
      const float dtMove = std::max(0.008f, totalTime_ - firstArrivalLastMoveTime_);
      const float speedPxPerSec = dist / dtMove;
      if (speedPxPerSec < 760.0f) {
        firstArrivalContactMovedPx_ += dist;
        if (firstArrivalContactMovedPx_ >= 14.0f * es && firstArrivalHoverSec_ >= 0.08f) {
          firstArrivalMeaningfulContact_ = true;
        }
      }
    }
    firstArrivalLastPx_ = px;
    firstArrivalLastPy_ = py;
    firstArrivalLastMoveTime_ = totalTime_;
  }

  if (pointerMoved) {
    const bool shouldGreet = interaction_.notifyCursorActive();
    if (shouldGreet &&
        state_ != HamsterState::Sleep &&
        state_ != HamsterState::Pickup &&
        state_ != HamsterState::Drag &&
        state_ != HamsterState::Fall &&
        state_ != HamsterState::Eat) {
      transitionTo(HamsterState::Greet, 2.0f);
      emitParticle(ParticleKind::Heart, x_, y_ - 125.0f * es);
    }
  }

  if (ball_.dragging && ball_.active) {
    const float r = ball_.radiusPx * es;
    const float prevBx = ball_.x;
    const float prevBy = ball_.y;
    const float nextBx = clampf(px - ballDragOffsetX_, r + 4.0f * es, width_ - r - 4.0f * es);
    const float nextBy = clampf(py - ballDragOffsetY_, r + 8.0f * es, floorY_);
    ball_.x = nextBx;
    ball_.y = nextBy;
    const float instVx = (nextBx - prevBx) * 34.0f;
    const float instVy = (nextBy - prevBy) * 34.0f;
    ballDragSmoothedVx_ = lerpf(ballDragSmoothedVx_, instVx, 0.32f);
    ballDragSmoothedVy_ = lerpf(ballDragSmoothedVy_, instVy, 0.32f);
    ballDragMovedPx_ += std::hypot(nextBx - prevBx, nextBy - prevBy);
    ball_.rotZ += (nextBx - prevBx) / std::max(r, 8.0f);
    ballPlay_.notifyUserInteraction(true, ball_);
    sleep_.resetInactivity();
    return;
  }

  if (feeding_.getDraggedSeed()) {
    feeding_.moveDraggedSeed(px, py);
    sleep_.resetInactivity();
    return;
  }

  if (state_ == HamsterState::Pickup || state_ == HamsterState::Drag) {
    transitionTo(HamsterState::Drag, 999.0f);
    const float nextX = clampf(px - dragOffsetX_, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
    const float nextY = clampf(py - dragOffsetY_, 65.0f * es, floorY_);
    if (activeManualPickup_ &&
        std::hypot(nextX - manualPickupStartX_, nextY - manualPickupStartY_) >= 6.0f) {
      manualPickupDragged_ = true;
    }
    const float instVx = (nextX - x_) * 30.0f;
    dragSmoothedVx_ = lerpf(dragSmoothedVx_, instVx, 0.25f);
    x_ = nextX;
    y_ = nextY;
    sleep_.resetInactivity();
    return;
  }

  const PointerZoneEvaluation zoneEval = interaction_.evaluatePointer(
      px, py, overPet, x_, y_, yaw_, es, pose_, totalTime_);

  if (state_ == HamsterState::Sleep) {
    if (overPet && (zoneEval.shouldTriggerHug || zoneEval.isPetting)) {
      sleep_.resetInactivity();
      pendingHugAfterWake_ = (zoneEval.zone == PetRegion::ChestBelly);
      interaction_.resetHugAccumulators();
      transitionTo(HamsterState::Wake, 0.9f);
    }
    return;
  }

  if (state_ == HamsterState::Wake) {
    if (pendingHugAfterWake_ && stateTime_ >= 0.72f &&
        (zoneEval.isNearChestBelly || zoneEval.shouldTriggerHug)) {
      sleep_.resetInactivity();
      pendingHugAfterWake_ = false;
      startHugAffection();
    }
    return;
  }

  const bool hugBlocked =
      (state_ == HamsterState::Sleep || state_ == HamsterState::Wake ||
       state_ == HamsterState::Eat || state_ == HamsterState::Zoomies ||
       state_ == HamsterState::Pickup || state_ == HamsterState::Drag ||
       state_ == HamsterState::Fall || state_ == HamsterState::Land ||
       state_ == HamsterState::Hide || state_ == HamsterState::Peek ||
       state_ == HamsterState::Flinch || state_ == HamsterState::Groom ||
       state_ == HamsterState::KickBall || state_ == HamsterState::PlayBall ||
       feedingPhase_ != FeedingPhase::None ||
       FeedingManager::isSeedHeldPhase(feedingPhase_) ||
       kickBall_.isActive() ||
       (ballPlay_.isActive() && !ballPlay_.isCommittedToEdgeExit()));

  if (!hugBlocked && hugPhase_ != HugAffectionPhase::None) {
    if (zoneEval.isNearChestBelly &&
        (zoneEval.zone == PetRegion::ChestBelly || zoneEval.zone == PetRegion::None)) {
      sleep_.resetInactivity();
      petRegion_ = PetRegion::ChestBelly;
      if (zoneEval.isChestBellyRubbing) {
        hugRubbingTimer_ = 0.45f;
      }
      if (hugPhase_ == HugAffectionPhase::HoldPose && zoneEval.isChestBellyRubbing) {
        hugVariationSeed_ += 1.23f;
        enterHugPhase(HugAffectionPhase::AffectionateWiggle, 3.0f);
      } else if ((hugPhase_ == HugAffectionPhase::LowerForepaws ||
                  hugPhase_ == HugAffectionPhase::ReturnToIdle) &&
                 (zoneEval.shouldTriggerHug || zoneEval.isChestBellyRubbing)) {
        enterHugPhase(HugAffectionPhase::RaiseForepaws, 0.28f);
      }
      if (zoneEval.isChestBellyRubbing && zoneEval.emitHeart) {
        emitParticle(
            ParticleKind::Heart,
            x_ + (nextFloat01(rng_) - 0.5f) * 28.0f * es,
            y_ - 125.0f * es);
      }
    } else if (overPet && zoneEval.isPetting &&
               (zoneEval.zone == PetRegion::Head ||
                zoneEval.zone == PetRegion::Back ||
                zoneEval.zone == PetRegion::Side)) {
      sleep_.resetInactivity();
      petRegion_ = zoneEval.zone;
      if (hugPhase_ == HugAffectionPhase::NoticeAffection ||
          hugPhase_ == HugAffectionPhase::RaiseForepaws ||
          hugPhase_ == HugAffectionPhase::OpenHugPose ||
          hugPhase_ == HugAffectionPhase::AffectionateWiggle ||
          hugPhase_ == HugAffectionPhase::HoldPose) {
        enterHugPhase(HugAffectionPhase::LowerForepaws, 0.42f);
      }
      if (zoneEval.emitHeart) {
        emitParticle(
            ParticleKind::Heart,
            x_ + (nextFloat01(rng_) - 0.5f) * 28.0f * es,
            y_ - 125.0f * es);
      }
    }
    return;
  }

  if (!hugBlocked && zoneEval.shouldTriggerHug && feedingPhase_ == FeedingPhase::None) {
    sleep_.resetInactivity();
    hugRubbingTimer_ = zoneEval.isChestBellyRubbing ? 0.45f : 0.0f;
    startHugAffection();
    if (zoneEval.isChestBellyRubbing && zoneEval.emitHeart) {
      emitParticle(
          ParticleKind::Heart,
          x_ + (nextFloat01(rng_) - 0.5f) * 28.0f * es,
          y_ - 125.0f * es);
    }
    return;
  }

  if (overPet && pointerMoved) {
    if (zoneEval.isPetting) {
      sleep_.resetInactivity();
      if (firstArrivalActive_) {
        firstArrivalMeaningfulContact_ = true;
      }
      if (state_ != HamsterState::Eat && state_ != HamsterState::Zoomies) {
        petRegion_ = (zoneEval.zone != PetRegion::None) ? zoneEval.zone : PetRegion::Head;
        transitionTo(HamsterState::Pet, 1.2f);
        if (zoneEval.emitHeart) {
          emitParticle(
              ParticleKind::Heart,
              x_ + (nextFloat01(rng_) - 0.5f) * 28.0f * es,
              y_ - 125.0f * es);
        }
      }
    }
  }
}

bool PonponStateMachine::onPointerDown(float px, float py, bool overPet) {
  sleep_.resetInactivity();
  const float es = effScale();

  if (SeedEntity* seed = feeding_.findSeedAt(px, py, es)) {
    feeding_.startDraggingSeed(seed->id);
    return true;
  }

  if (overPet) {
    const bool wasProtectedState =
        (state_ == HamsterState::Sleep || state_ == HamsterState::Eat ||
         state_ == HamsterState::Pickup || state_ == HamsterState::Drag ||
         state_ == HamsterState::Fall);

    if (state_ == HamsterState::Sleep || state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
      if (state_ == HamsterState::Sleep) {
        interaction_.resetClicks();
      }
      transitionTo(HamsterState::Wake, 0.65f);
    }

    if (state_ == HamsterState::Eat) {
      interaction_.resetClicks();
      interruptFeeding(true);
      dragOffsetX_ = px - x_;
      dragOffsetY_ = py - y_;
      dragSmoothedVx_ = 0.0f;
      activeManualPickup_ = true;
      manualPickupDragged_ = false;
      manualPickupStartX_ = x_;
      manualPickupStartY_ = y_;
      manualDropPendingLand_ = false;
      transitionTo(HamsterState::Pickup, 0.3f);
      eyes_.triggerStartle();
      squashVel_ = -1.8f;
      return true;
    }

    if (wasProtectedState) {
      interaction_.resetClicks();
      return true;
    }

    if (breakActive_ && breakPhase_ == BreakPhase::Focus) {
      interaction_.resetClicks();
    } else if (interaction_.registerClick(totalTime_) == InteractionTracker::ClickType::Triple) {
      commandZoomies();
      return true;
    }

    if (feedingPhase_ != FeedingPhase::None) {
      interruptFeeding(false);
    }
    if (hugPhase_ != HugAffectionPhase::None) {
      cancelHugPose(true);
    }

    dragOffsetX_ = px - x_;
    dragOffsetY_ = py - y_;
    dragSmoothedVx_ = 0.0f;
    activeManualPickup_ = true;
    manualPickupDragged_ = false;
    manualPickupStartX_ = x_;
    manualPickupStartY_ = y_;
    manualDropPendingLand_ = false;
    transitionTo(HamsterState::Pickup, 0.3f);
    eyes_.triggerStartle();
    squashVel_ = -1.8f;
    return true;
  }

  if (hitTestBall(px, py)) {
    ball_.dragging = true;
    ball_.vx = 0.0f;
    ball_.vy = 0.0f;
    ballDragOffsetX_ = px - ball_.x;
    ballDragOffsetY_ = py - ball_.y;
    ballDragSmoothedVx_ = 0.0f;
    ballDragSmoothedVy_ = 0.0f;
    ballDragMovedPx_ = 0.0f;
    ballPlay_.notifyUserInteraction(true, ball_);
    return true;
  }

  return false;
}

void PonponStateMachine::onPointerUp() {
  const float es = effScale();

  if (ball_.dragging) {
    ball_.dragging = false;
    if (ball_.active) {
      if (ballDragMovedPx_ > 6.0f * es) {
        ball_.vx = clampf(ballDragSmoothedVx_ * 0.62f, -740.0f * es, 740.0f * es);
        ball_.vy = clampf(ballDragSmoothedVy_ * 0.45f, -620.0f * es, 220.0f * es);
      } else {
        const float dx = cursorX_ - ball_.x;
        ball_.vx = (dx >= 0.0f ? -1.0f : 1.0f) * 240.0f * es;
        ball_.vy = -190.0f * es;
      }
      ballPlay_.notifyUserInteraction(false, ball_);
    }
    return;
  }

  if (feeding_.getDraggedSeed()) {
    feeding_.releaseDraggedSeed(floorY_);
    return;
  }

  if (state_ != HamsterState::Pickup && state_ != HamsterState::Drag) return;

  const bool movedDuringDrag =
      manualPickupDragged_ ||
      std::hypot(x_ - manualPickupStartX_, y_ - manualPickupStartY_) >= 6.0f;
  const bool wasManual = activeManualPickup_ && movedDuringDrag;
  activeManualPickup_ = false;
  manualPickupDragged_ = false;

  if (state_ == HamsterState::Pickup && stateTime_ < 0.22f &&
      std::abs(y_ - floorY_) < 12.0f * es) {
    manualDropPendingLand_ = false;
    y_ = floorY_;
    transitionTo(HamsterState::Flinch, 0.45f);
    eyes_.triggerStartle();
    squashVel_ = 2.8f;
  } else if (y_ < floorY_ - 4.0f * es) {
    manualDropPendingLand_ = wasManual;
    vx_ = clampf(dragSmoothedVx_ * 0.35f, -360.0f * es, 360.0f * es);
    vy_ = 0.0f;
    transitionTo(HamsterState::Fall, 5.0f);
  } else {
    manualDropPendingLand_ = false;
    y_ = floorY_;
    transitionTo(HamsterState::Land, 0.42f);
    squashVel_ = 3.2f;
    if (wasManual) {
      ++committedManualDropSessionId_;
      committedManualDropX_ = x_;
      committedManualDropY_ = y_;
    }
  }
}

void PonponStateMachine::onPointerCancel() {
  if (ball_.dragging) {
    ball_.dragging = false;
    ballPlay_.notifyUserInteraction(false, ball_);
  }
  if (feeding_.getDraggedSeed()) {
    feeding_.releaseDraggedSeed(floorY_);
  }
  if (state_ != HamsterState::Pickup && state_ != HamsterState::Drag) return;
  activeManualPickup_ = false;
  manualPickupDragged_ = false;
  manualDropPendingLand_ = false;
  const float es = effScale();
  if (y_ < floorY_ - 4.0f * es) {
    vx_ = clampf(dragSmoothedVx_ * 0.25f, -240.0f * es, 240.0f * es);
    vy_ = 0.0f;
    transitionTo(HamsterState::Fall, 5.0f);
  } else {
    y_ = floorY_;
    transitionTo(HamsterState::Idle, 2.5f);
  }
}

const SceneSnapshot& PonponStateMachine::update(float rawDt) {
  const float dt = clampf(rawDt, 0.0001f, 0.05f);
  const float es = effScale();
  totalTime_ += dt;
  stateTime_ += dt;
  cursorApproachCooldown_ = std::max(0.0f, cursorApproachCooldown_ - dt);
  hugRubbingTimer_ = std::max(0.0f, hugRubbingTimer_ - dt);
  house_.bounce = std::max(0.0f, house_.bounce - dt * 3.8f);

  interaction_.tick(dt);
  if (firstArrivalActive_ && cursorInsidePet_) {
    firstArrivalHoverSec_ += dt;
    if (firstArrivalHoverSec_ >= 0.22f) {
      firstArrivalMeaningfulContact_ = true;
    }
  }
  feeding_.updatePhysics(dt, floorY_, width_, es);
  if (!kickBall_.isActive()) {
    updateBallPhysics(dt);
  }
  updateParticles(dt);

  const bool isPickedState = (state_ == HamsterState::Pickup || state_ == HamsterState::Drag);
  if (isPickedState) {
    dragSmoothedVx_ *= std::exp(-8.5f * dt);
  }

  // Squash & stretch impulse spring
  if (state_ == HamsterState::Zoomies && hasZoomiesOut_) {
    squashVal_ = lerpf(squashVal_, zoomiesOut_.squash, smoothFactor(16.0f, dt));
    squashVel_ = 0.0f;
  } else {
    const float targetSquash = isPickedState
        ? (-0.055f - 0.010f * std::sin(totalTime_ * 6.5f))
        : 0.0f;
    const float springF = -78.0f * (squashVal_ - targetSquash) - 13.0f * squashVel_;
    squashVel_ += springF * dt;
    squashVal_ = clampf(squashVal_ + squashVel_ * dt, -0.14f, 0.16f);
  }

  SeedEntity* targetSeed = feeding_.getActiveTargetSeed();
  const bool feedingBlockedByState =
      kickBall_.isActive() ||
      (state_ == HamsterState::Sleep || state_ == HamsterState::Pickup ||
       state_ == HamsterState::Drag || state_ == HamsterState::Fall ||
       state_ == HamsterState::Land || state_ == HamsterState::Zoomies ||
       state_ == HamsterState::Pet || state_ == HamsterState::Flinch ||
       state_ == HamsterState::KickBall);
  const bool ballBlockedByState =
      (state_ == HamsterState::Sleep || state_ == HamsterState::Pickup ||
       state_ == HamsterState::Drag || state_ == HamsterState::Fall ||
       state_ == HamsterState::Land || state_ == HamsterState::Zoomies ||
       state_ == HamsterState::Pet || state_ == HamsterState::Flinch);

  if (!feedingBlockedByState && (feedingPhase_ != FeedingPhase::None || targetSeed != nullptr)) {
    if (feedingPhase_ == FeedingPhase::None && targetSeed != nullptr) {
      enterFeedingPhase(FeedingPhase::SeedSpawned, 0.25f);
    }
    if (state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
      transitionTo(HamsterState::Wake, 0.45f);
    } else {
      runFeedingStateMachine(dt, targetSeed);
    }
  } else if (kickBall_.isActive()) {
    if (ballBlockedByState) {
      kickBallOut_ = kickBall_.step(dt, x_, width_, height_, floorY_, es, ball_, true);
      hasKickBallOut_ = true;
      updateStateBehavior(dt);
    } else {
      runKickBallBehavior(dt);
    }
  } else if (ballPlay_.isActive()) {
    hasKickBallOut_ = false;
    if (ballBlockedByState) {
      ballPlayOut_ = ballPlay_.step(dt, x_, width_, es, ball_, true, rng_);
      hasBallPlayOut_ = true;
      updateStateBehavior(dt);
    } else {
      runBallPlayBehavior(dt);
    }
  } else {
    hasBallPlayOut_ = false;
    hasKickBallOut_ = false;
    updateStateBehavior(dt);
  }

  if (state_ == HamsterState::Pet && hugPhase_ != HugAffectionPhase::None) {
    runHugStateMachine(dt);
  }

  // Break Together: update Study Buddy props & Focus settling
  const bool inActiveFocus = breakActive_ && breakPhase_ == BreakPhase::Focus && !breakPaused_;
  const bool showStudyProps =
      inActiveFocus &&
      breakPersonality_ == FocusPersonality::Study &&
      !isDraggingAny() &&
      feedingPhase_ == FeedingPhase::None &&
      !ballPlay_.isActive() &&
      !kickBall_.isActive();
  if (showStudyProps) {
    studyPropAmount_ = lerpf(studyPropAmount_, 1.0f, smoothFactor(5.5f, dt));
    if (state_ == HamsterState::Idle || state_ == HamsterState::LookAround || state_ == HamsterState::Sniff) {
      // Face the viewer squarely behind the miniature open book, matching Electron Study Buddy.
      targetYaw_ = 0.0f;
      studyClockCycleTimer_ -= dt;
      if (studyClockCycleTimer_ <= 0.0f) {
        studyClockCycleTimer_ = 14.5f;
      }
      const bool inClockGlance = studyClockCycleTimer_ > 12.6f;
      studyClockGlance_ = lerpf(studyClockGlance_, inClockGlance ? 1.0f : 0.0f, smoothFactor(5.0f, dt));

      studyPageFlipTimer_ -= dt;
      if (studyPageFlipTimer_ <= 0.0f) {
        studyPageFlipTimer_ = 9.5f;
        studyPageFlip_ = 0.001f;
      }
      if (studyPageFlip_ > 0.0f) {
        studyPageFlip_ += dt * 1.45f;
        if (studyPageFlip_ >= 1.0f) {
          studyPageFlip_ = 0.0f;
        }
      }
    } else {
      studyClockGlance_ = lerpf(studyClockGlance_, 0.0f, smoothFactor(5.0f, dt));
    }
  } else {
    studyPropAmount_ = std::max(0.0f, studyPropAmount_ - dt * 3.8f);
    studyClockGlance_ = 0.0f;
    studyPageFlip_ = 0.0f;
  }

  // Sleepy focus settles into a cozy nap when idle
  if (inActiveFocus &&
      breakPersonality_ == FocusPersonality::Sleepy &&
      (state_ == HamsterState::Idle || state_ == HamsterState::Sniff ||
       state_ == HamsterState::LookAround || state_ == HamsterState::Groom) &&
      stateTime_ > 0.65f &&
      feedingPhase_ == FeedingPhase::None &&
      !ballPlay_.isActive() &&
      !kickBall_.isActive() &&
      !isDraggingAny()) {
    sleep_.enterSleep(false);
    transitionTo(HamsterState::Sleep, 9999.0f);
  }

  // 75s inactivity auto-sleep check (disabled during active Break Together unless Sleepy)
  const bool blockAutoSleep =
      breakActive_ && breakPhase_ != BreakPhase::Idle &&
      !(breakPhase_ == BreakPhase::Focus && breakPersonality_ == FocusPersonality::Sleepy);
  const bool canAutoSleep =
      !blockAutoSleep &&
      !firstArrivalActive_ &&
      (state_ == HamsterState::Idle || state_ == HamsterState::Sniff ||
       state_ == HamsterState::LookAround || state_ == HamsterState::Groom) &&
      feedingPhase_ == FeedingPhase::None &&
      !ballPlay_.isActive() &&
      !kickBall_.isActive();
  if (sleep_.tickAwake(dt, canAutoSleep)) {
    sleep_.enterSleep(false);
    transitionTo(HamsterState::Sleep, 9999.0f);
  }

  if (state_ == HamsterState::Sleep) {
    const float targetNest = (stateTime_ > 0.12f) ? clampf((stateTime_ - 0.12f) / 0.72f, 0.0f, 1.0f) : 0.0f;
    sleepNestAmount_ = lerpf(sleepNestAmount_, targetNest, smoothFactor(5.8f, dt));
    sleepNestHoldTimer_ = 0.24f;
  } else if (state_ == HamsterState::Wake && sleepNestAmount_ > 0.001f) {
    if (sleepNestHoldTimer_ > 0.0f) {
      sleepNestHoldTimer_ = std::max(0.0f, sleepNestHoldTimer_ - dt);
    } else {
      sleepNestAmount_ = std::max(0.0f, sleepNestAmount_ - dt * 1.15f);
    }
  } else if (sleepNestAmount_ > 0.0f) {
    sleepNestAmount_ = std::max(0.0f, sleepNestAmount_ - dt * 1.85f);
  }

  updatePoseAndOrientation(dt);
  syncSnapshot();
  return snapshot_;
}

void PonponStateMachine::enterHugPhase(HugAffectionPhase phase, float durationSec) {
  hugPhase_ = phase;
  hugPhaseTime_ = 0.0f;
  hugPhaseDuration_ = durationSec;
}

void PonponStateMachine::startHugAffection() {
  vx_ = 0.0f;
  hasMoveTargetX_ = false;
  targetYaw_ = yaw_;
  petRegion_ = PetRegion::ChestBelly;
  hugWiggleTime_ = 0.0f;
  hugVariationSeed_ += 0.73f;
  transitionTo(HamsterState::Pet, 8.0f);
  enterHugPhase(HugAffectionPhase::NoticeAffection, 0.30f);
}

void PonponStateMachine::cancelHugPose(bool applyCooldown) {
  if (hugPhase_ == HugAffectionPhase::None) return;
  hugPhase_ = HugAffectionPhase::None;
  hugPhaseTime_ = 0.0f;
  hugPhaseDuration_ = 0.0f;
  hugRubbingTimer_ = 0.0f;
  petRegion_ = PetRegion::None;
  if (applyCooldown) {
    interaction_.startHugCooldown(kHugCooldownSec);
    interaction_.lockHugUntilExit();
  }
}

void PonponStateMachine::runHugStateMachine(float dt) {
  hugPhaseTime_ += dt;
  if (hugPhase_ == HugAffectionPhase::NoticeAffection ||
      hugPhase_ == HugAffectionPhase::RaiseForepaws ||
      hugPhase_ == HugAffectionPhase::OpenHugPose ||
      hugPhase_ == HugAffectionPhase::AffectionateWiggle) {
    hugWiggleTime_ += dt;
  }

  switch (hugPhase_) {
    case HugAffectionPhase::NoticeAffection:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        enterHugPhase(HugAffectionPhase::RaiseForepaws, 0.28f);
      }
      break;
    case HugAffectionPhase::RaiseForepaws:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        enterHugPhase(HugAffectionPhase::OpenHugPose, 0.28f);
      }
      break;
    case HugAffectionPhase::OpenHugPose:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        enterHugPhase(
            HugAffectionPhase::AffectionateWiggle,
            hugRubbingTimer_ > 0.0f ? 3.0f : 1.8f);
      }
      break;
    case HugAffectionPhase::AffectionateWiggle: {
      const float awaySec = interaction_.getChestAwaySec();
      const float minWiggleSec = (hugRubbingTimer_ > 0.0f) ? 0.75f : 0.45f;
      if ((hugPhaseTime_ >= minWiggleSec && awaySec >= 0.36f) ||
          hugPhaseTime_ >= hugPhaseDuration_) {
        enterHugPhase(HugAffectionPhase::HoldPose, 0.65f);
      }
      break;
    }
    case HugAffectionPhase::HoldPose:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        enterHugPhase(HugAffectionPhase::LowerForepaws, 0.48f);
      }
      break;
    case HugAffectionPhase::LowerForepaws:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        if (petRegion_ != PetRegion::ChestBelly &&
            petRegion_ != PetRegion::None &&
            interaction_.isActivelyPetting()) {
          hugPhase_ = HugAffectionPhase::None;
          hugPhaseTime_ = 0.0f;
          hugRubbingTimer_ = 0.0f;
          interaction_.startHugCooldown(1.8f);
          stateTime_ = 0.0f;
          stateDuration_ = 1.2f;
        } else {
          enterHugPhase(HugAffectionPhase::ReturnToIdle, 0.24f);
        }
      }
      break;
    case HugAffectionPhase::ReturnToIdle:
      if (hugPhaseTime_ >= hugPhaseDuration_) {
        hugPhase_ = HugAffectionPhase::None;
        hugPhaseTime_ = 0.0f;
        hugRubbingTimer_ = 0.0f;
        petRegion_ = PetRegion::None;
        interaction_.startHugCooldown(kHugCooldownSec);
        interaction_.lockHugUntilExit();
        transitionTo(HamsterState::Idle, 2.6f);
      }
      break;
    case HugAffectionPhase::None:
    default:
      break;
  }
}

void PonponStateMachine::resetSeedTurnTracking() {
  seedCommittedSideMode_ = 0;
  seedSpinSide_ = (std::sin(yaw_) >= 0.0f) ? 1 : -1;
  seedTurnActive_ = false;
  seedTurnDwellSec_ = 0.0f;
}

SeedRelativeResult PonponStateMachine::stepSeedOrientationTurn(
    float dt,
    const SeedEntity& seed,
    bool allowBodyTurn) {
  SeedRelativeInput in{};
  in.petX = x_;
  in.petY = y_;
  in.petYaw = yaw_;
  in.petScale = effScale();
  in.headPosY = pose_.headPos.y;
  in.seedX = seed.x;
  in.seedY = seed.y;
  in.committedSideMode = seedCommittedSideMode_;
  in.committedSpinSide = seedSpinSide_;
  in.turnWasActive = seedTurnActive_;

  const SeedRelativeResult rel = computeSeedTargetRelative(in);
  seedCommittedSideMode_ = rel.sideMode;
  seedSpinSide_ = rel.spinSide;
  if (rel.sideMode != 0) {
    feedStopDir_ = rel.sideMode;
  } else if (std::abs(rel.dxPx) > 4.0f) {
    feedStopDir_ = (rel.dxPx >= 0.0f) ? 1 : -1;
  }

  if (!allowBodyTurn) {
    seedTurnDwellSec_ = 0.0f;
    seedTurnActive_ = false;
    return rel;
  }

  if (rel.needsBodyTurn) {
    seedTurnDwellSec_ += dt;
    if (seedTurnDwellSec_ >= kSeedTurnDwellSec) {
      seedTurnActive_ = true;
      targetYaw_ = rel.desiredBodyYaw;
    }
  } else {
    seedTurnDwellSec_ = std::max(0.0f, seedTurnDwellSec_ - dt * 3.0f);
    if (seedTurnActive_) {
      seedTurnActive_ = false;
      targetYaw_ = yaw_;
    }
  }
  return rel;
}

void PonponStateMachine::enterFeedingPhase(FeedingPhase phase, float durationSec) {
  feedingPhase_ = phase;
  feedingPhaseTime_ = 0.0f;
  feedingPhaseDuration_ = durationSec;
}

void PonponStateMachine::interruptFeeding(bool consumeIfMostlyEaten) {
  resetSeedTurnTracking();
  if (feedingPhase_ == FeedingPhase::None) return;
  feeding_.consumeActiveSeedsIfNeeded(
      consumeIfMostlyEaten,
      feedingPhase_,
      x_,
      y_,
      yaw_,
      floorY_,
      width_,
      effScale());
  feedingPhase_ = FeedingPhase::None;
  feedingPhaseTime_ = 0.0f;
}

void PonponStateMachine::runFeedingStateMachine(float dt, SeedEntity* seed) {
  const float es = effScale();
  feedingPhaseTime_ += dt;

  if (feedingPhase_ == FeedingPhase::Finishing) {
    vx_ = 0.0f;
    if (feedingPhaseTime_ >= feedingPhaseDuration_) {
      satisfiedHeartIssued_ = false;
      enterFeedingPhase(FeedingPhase::Satisfied, 0.95f);
    }
    return;
  }

  if (feedingPhase_ == FeedingPhase::Satisfied) {
    vx_ = 0.0f;
    if (!satisfiedHeartIssued_ && feedingPhaseTime_ >= 0.28f) {
      satisfiedHeartIssued_ = true;
      if (nextFloat01(rng_) < 0.55f) {
        emitParticle(ParticleKind::Heart, x_, y_ - 122.0f * es);
      }
    }
    if (feedingPhaseTime_ >= feedingPhaseDuration_) {
      enterFeedingPhase(FeedingPhase::Returning, 0.55f);
    }
    return;
  }

  if (feedingPhase_ == FeedingPhase::Returning) {
    vx_ = 0.0f;
    targetYaw_ = (std::abs(yaw_) > 0.28f) ? clampf(yaw_ * 0.4f, -0.25f, 0.25f) : yaw_;
    if (feedingPhaseTime_ >= feedingPhaseDuration_) {
      feedingPhase_ = FeedingPhase::None;
      feedingPhaseTime_ = 0.0f;
      resetSeedTurnTracking();
      if (preFeedSleepInactivitySec_ >= kSleepInactivitySec * 0.55f) {
        sleep_.inactivitySec = std::max(sleep_.inactivitySec, preFeedSleepInactivitySec_ * 0.85f);
        transitionTo(HamsterState::Idle, 2.4f);
      } else if (preFeedState_ == HamsterState::Walk && hasPreFeedMoveTargetX_) {
        hasMoveTargetX_ = true;
        moveTargetX_ = preFeedMoveTargetX_;
        transitionTo(HamsterState::Walk, 3.5f);
      } else {
        transitionTo(HamsterState::Idle, 2.6f);
      }
    }
    return;
  }

  if (!seed) {
    feedingPhase_ = FeedingPhase::None;
    resetSeedTurnTracking();
    transitionTo(HamsterState::Idle, 2.4f);
    return;
  }

  if (seed->dragging) {
    seed->state = SeedState::Dragged;
    vx_ = 0.0f;
    if (state_ != HamsterState::Sniff) {
      transitionTo(HamsterState::Sniff, 4.0f);
    }
    if (feedingPhase_ == FeedingPhase::Approaching || feedingPhase_ == FeedingPhase::Inspecting) {
      enterFeedingPhase(FeedingPhase::Noticing, 0.35f);
    }
    stepSeedOrientationTurn(dt, *seed, true);
    return;
  }

  const float dx = seed->x - x_;
  const float dist = std::abs(dx);
  const int dir = (dx >= 0.0f) ? 1 : -1;
  const float desiredSideYaw = static_cast<float>(dir) * kPi * 0.48f;

  switch (feedingPhase_) {
    case FeedingPhase::SeedSpawned: {
      vx_ = 0.0f;
      const SeedRelativeResult rel = stepSeedOrientationTurn(dt, *seed, true);
      if (seed->grounded || feedingPhaseTime_ >= 0.35f) {
        if (state_ == HamsterState::Walk || state_ == HamsterState::Run ||
            state_ == HamsterState::Hide || state_ == HamsterState::Peek) {
          preFeedState_ = HamsterState::Walk;
        } else if (state_ == HamsterState::Groom) {
          preFeedState_ = HamsterState::Groom;
        } else {
          preFeedState_ = HamsterState::Idle;
        }
        hasPreFeedMoveTargetX_ = hasMoveTargetX_;
        preFeedMoveTargetX_ = moveTargetX_;
        preFeedSleepInactivitySec_ = sleep_.inactivitySec;
        if (rel.sideMode != 0) {
          feedStopDir_ = rel.sideMode;
        } else if (std::abs(dx) > 4.0f) {
          feedStopDir_ = dir;
        }
        seed->state = SeedState::Targeted;
        transitionTo(HamsterState::Sniff, 4.0f);
        enterFeedingPhase(
            FeedingPhase::Noticing,
            0.56f + static_cast<float>((seed->id * 17u) % 16u) * 0.01f);
      }
      break;
    }

    case FeedingPhase::Noticing: {
      seed->state = SeedState::Targeted;
      vx_ = 0.0f;
      const SeedRelativeResult rel = stepSeedOrientationTurn(dt, *seed, true);
      const bool nearElevatedPaws =
          (seed->y >= y_ - 125.0f * es) &&
          (seed->y < floorY_ - 20.0f * es) &&
          (dist <= 52.0f * es) &&
          (rel.absAzimuth < 0.95f);
      if (nearElevatedPaws) {
        seed->state = SeedState::Eating;
        seedHandoverProgress_ = 1.0f;
        transitionTo(HamsterState::Eat, 5.2f);
        enterFeedingPhase(FeedingPhase::Holding, 0.36f);
        break;
      }
      if (feedingPhaseTime_ >= feedingPhaseDuration_) {
        if (dist > 82.0f * es) {
          transitionTo(HamsterState::Walk, 10.0f);
          enterFeedingPhase(FeedingPhase::Approaching, 10.0f);
        } else {
          transitionTo(HamsterState::Eat, 8.0f);
          enterFeedingPhase(
              FeedingPhase::Inspecting,
              0.64f + static_cast<float>((seed->id * 31u) % 28u) * 0.01f);
        }
      }
      break;
    }

    case FeedingPhase::Approaching: {
      seed->state = SeedState::Targeted;
      feedStopDir_ = dir;
      const float stopOffset = 72.0f * es;
      const float stopX = clampf(seed->x - static_cast<float>(dir) * stopOffset, 28.0f * es, width_ - 28.0f * es);
      const float rem = stopX - x_;

      if (!seed->grounded && std::abs(seed->y - floorY_) > 70.0f * es) {
        vx_ = 0.0f;
        transitionTo(HamsterState::Sniff, 4.0f);
        enterFeedingPhase(FeedingPhase::Noticing, 0.35f);
        stepSeedOrientationTurn(dt, *seed, true);
        break;
      }

      if (dist <= 76.0f * es || std::abs(rem) < 8.0f * es) {
        vx_ = 0.0f;
        transitionTo(HamsterState::Eat, 8.0f);
        enterFeedingPhase(
            FeedingPhase::Inspecting,
            0.62f + static_cast<float>((seed->id * 31u) % 28u) * 0.01f);
        stepSeedOrientationTurn(dt, *seed, true);
      } else {
        if (state_ != HamsterState::Walk) {
          transitionTo(HamsterState::Walk, 10.0f);
        }
        const int stepDir = (rem >= 0.0f) ? 1 : -1;
        const float walkYaw = static_cast<float>(stepDir) * kPi * 0.42f;
        const float turnErr = std::abs(normalizeAngle(walkYaw - yaw_));
        targetYaw_ = walkYaw;
        seedTurnActive_ = (turnErr > kSeedBodyTurnExitRad);
        if (turnErr > kSeedApproachTurnAlignRad) {
          vx_ = 0.0f;
        } else {
          const float turnSlow = clampf(
              std::cos((turnErr / kSeedApproachTurnAlignRad) * (kPi * 0.32f)),
              0.38f,
              1.0f);
          const float slowNear = clampf(std::abs(rem) / (46.0f * es), 0.48f, 1.0f);
          const float speed =
              kWalkSpeedPx * 1.18f * slowNear * turnSlow * es * getQuadrupedReadyFactor();
          vx_ = static_cast<float>(stepDir) * speed;
          x_ = clampf(x_ + vx_ * dt, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
          advanceGaitPhase(dt, std::max(std::abs(vx_), turnErr > 0.35f ? 65.0f * es : 0.0f), false);
        }
      }
      break;
    }

    case FeedingPhase::Inspecting: {
      seed->state = SeedState::Targeted;
      vx_ = 0.0f;
      const SeedRelativeResult rel = stepSeedOrientationTurn(dt, *seed, true);

      if (dist > 105.0f * es) {
        transitionTo(HamsterState::Walk, 10.0f);
        enterFeedingPhase(FeedingPhase::Approaching, 10.0f);
        break;
      }

      const float yawRemaining = std::abs(normalizeAngle(targetYaw_ - yaw_));
      const bool readyToGrasp =
          (feedingPhaseTime_ >= feedingPhaseDuration_) &&
          ((!rel.needsBodyTurn && yawRemaining <= 0.45f) ||
           feedingPhaseTime_ >= feedingPhaseDuration_ + 0.55f);

      if (readyToGrasp) {
        seed->state = SeedState::Eating;
        pickupStartX_ = x_;
        pickupSeedStartRot_ = normalizeAngle(seed->rotation - yaw_);
        const float unitPx = kBasePetHeightPx * es;
        const bool frontOnly = (std::abs(std::sin(yaw_)) < 0.45f) && (dist < 42.0f * es);
        pickupSeedLocalPos_ = frontOnly
            ? Vec3{clampf(dx / unitPx, -0.16f, 0.16f), 0.066f, 0.27f}
            : Vec3{0.0f, 0.066f, clampf(dist / unitPx, 0.24f, 0.44f)};
        seedHandoverProgress_ = 0.0f;
        transitionTo(HamsterState::Eat, 6.5f);
        enterFeedingPhase(FeedingPhase::PickingUp, 0.68f);
      }
      break;
    }

    case FeedingPhase::PickingUp: {
      seed->state = SeedState::Eating;
      const float p = clampf(feedingPhaseTime_ / std::max(0.1f, feedingPhaseDuration_), 0.0f, 1.0f);
      const float unitPx = kBasePetHeightPx * es;
      const bool frontOnly =
          (std::abs(std::sin(yaw_)) < 0.45f) &&
          (std::abs(seed->x - pickupStartX_) < 42.0f * es);

      if (p < 0.38f) {
        if (frontOnly) {
          vx_ = 0.0f;
          targetYaw_ = yaw_;
          pickupSeedLocalPos_ = {clampf((seed->x - x_) / unitPx, -0.16f, 0.16f), 0.066f, 0.27f};
        } else {
          const float reachU = p / 0.38f;
          const float reachEase = reachU * reachU * (3.0f - 2.0f * reachU);
          const float targetGraspDist = std::min(std::abs(seed->x - pickupStartX_), 48.0f * es);
          const float graspX = clampf(
              seed->x - static_cast<float>(feedStopDir_) * std::max(38.0f * es, targetGraspDist),
              28.0f * es,
              width_ - 28.0f * es);
          const float prevX = x_;
          x_ = lerpf(pickupStartX_, graspX, reachEase);
          const float movedPx = std::abs(x_ - prevX);
          if (movedPx > 0.05f) {
            advanceGaitPhase(dt, movedPx / dt, false);
          }
          const float localZ = clampf(std::abs(seed->x - x_) / unitPx, 0.23f, 0.40f);
          pickupSeedLocalPos_ = {0.0f, 0.066f, localZ};
          targetYaw_ = desiredSideYaw;
        }
        seedHandoverProgress_ = p * 0.4f;
      } else {
        vx_ = 0.0f;
        const float liftU = (p - 0.38f) / 0.62f;
        const float liftEase = liftU * liftU * (3.0f - 2.0f * liftU);
        const float settleYawU = clampf((p - 0.38f) / 0.48f, 0.0f, 1.0f);
        const float settleYawEase = settleYawU * settleYawU * (3.0f - 2.0f * settleYawU);
        if (!frontOnly) {
          targetYaw_ = lerpAngle(desiredSideYaw, static_cast<float>(feedStopDir_) * 0.36f, settleYawEase);
        }
        seedHandoverProgress_ = 0.4f + liftEase * 0.6f;
        seed->x = x_ + std::sin(yaw_) * pose_.heldSeedPos.z * unitPx;
        seed->y = y_ - pose_.heldSeedPos.y * unitPx;
      }

      if (p >= 1.0f) {
        seedHandoverProgress_ = 1.0f;
        enterFeedingPhase(FeedingPhase::Holding, 0.42f);
      }
      break;
    }

    case FeedingPhase::Holding: {
      seed->state = SeedState::Eating;
      vx_ = 0.0f;
      const float unitPx = kBasePetHeightPx * es;
      seed->x = x_ + std::sin(yaw_) * pose_.heldSeedPos.z * unitPx;
      seed->y = y_ - pose_.heldSeedPos.y * unitPx;
      if (feedingPhaseTime_ >= feedingPhaseDuration_) {
        enterFeedingPhase(
            FeedingPhase::Eating,
            3.2f + static_cast<float>((seed->id * 19u) % 8u) * 0.1f);
      }
      break;
    }

    case FeedingPhase::Eating: {
      seed->state = SeedState::Eating;
      vx_ = 0.0f;
      const float prog = clampf(feedingPhaseTime_ / std::max(0.5f, feedingPhaseDuration_), 0.0f, 1.0f);
      seed->eatenProgress = prog;
      const float unitPx = kBasePetHeightPx * es;
      seed->x = x_ + std::sin(yaw_) * pose_.heldSeedPos.z * unitPx;
      seed->y = y_ - pose_.heldSeedPos.y * unitPx;

      if (prog < 0.88f && nextFloat01(rng_) < dt * 2.1f) {
        emitParticle(
            ParticleKind::Husk,
            seed->x + (nextFloat01(rng_) - 0.5f) * 18.0f * es,
            seed->y + 4.0f * es);
      }

      if (feedingPhaseTime_ >= feedingPhaseDuration_) {
        seed->eatenProgress = 1.0f;
        seed->state = SeedState::Consumed;
        enterFeedingPhase(FeedingPhase::Finishing, 0.92f);
      }
      break;
    }

    default:
      break;
  }
}

void PonponStateMachine::runBallPlayBehavior(float dt) {
  const float es = effScale();
  ballPlayOut_ = ballPlay_.step(dt, x_, width_, es, ball_, false, rng_);
  hasBallPlayOut_ = true;

  if (ballPlayOut_.emitSparkle) {
    emitParticle(ParticleKind::Sparkle, ball_.x, ball_.y - 24.0f * es);
  }
  if (ballPlayOut_.emitHeart) {
    emitParticle(ParticleKind::Heart, x_, y_ - 122.0f * es);
  }

  if (ballPlayOut_.finishedToIdle) {
    vx_ = 0.0f;
    y_ = floorY_;
    targetYaw_ = 0.0f;
    hasBallPlayOut_ = false;
    transitionTo(HamsterState::Idle, 2.8f);
    return;
  }

  if (ballPlayOut_.phase == BallSessionPhase::Hide) {
    hideRight_ = ballPlay_.exitRight;
  }

  if (state_ != ballPlayOut_.desiredPetState) {
    transitionTo(ballPlayOut_.desiredPetState, 12.0f);
  }

  if (ballPlayOut_.hasTargetYaw) {
    targetYaw_ = ballPlayOut_.targetYaw;
  }

  if (ballPlayOut_.ballHopOffsetY < 0.0f) {
    y_ = floorY_ + ballPlayOut_.ballHopOffsetY;
  } else if (state_ != HamsterState::Pickup && state_ != HamsterState::Drag && state_ != HamsterState::Fall) {
    y_ = floorY_;
  }

  if (ballPlayOut_.phase == BallSessionPhase::Hide && ballPlayOut_.hasMoveTargetX) {
    vx_ = 0.0f;
    x_ = lerpf(x_, ballPlayOut_.moveTargetX, smoothFactor(5.2f, dt));
  } else if (ballPlayOut_.hasMoveTargetX &&
             (ballPlayOut_.desiredPetState == HamsterState::Walk ||
              ballPlayOut_.desiredPetState == HamsterState::Run ||
              ballPlayOut_.desiredPetState == HamsterState::PlayBall)) {
    const float rem = ballPlayOut_.moveTargetX - x_;
    if (std::abs(rem) > 4.0f * es) {
      const int dir = (rem >= 0.0f) ? 1 : -1;
      const float walkYaw = static_cast<float>(dir) * kPi * 0.42f;
      const float turnErr = std::abs(normalizeAngle(walkYaw - yaw_));
      const float turnSlow = clampf(std::cos(turnErr * 0.65f), 0.12f, 1.0f);
      const float distEase = clampf(std::abs(rem) / (26.0f * es), 0.32f, 1.0f);
      const float desiredVx =
          static_cast<float>(dir) * ballPlayOut_.moveSpeedPx * turnSlow * distEase * getQuadrupedReadyFactor();
      vx_ = lerpf(vx_, desiredVx, smoothFactor(10.5f, dt));
      const float minClamp = (ballPlayOut_.phase == BallSessionPhase::ChaseEdge) ? (-42.0f * es) : (22.0f * es);
      const float maxClamp = (ballPlayOut_.phase == BallSessionPhase::ChaseEdge) ? (width_ + 42.0f * es) : (width_ - 22.0f * es);
      x_ = clampf(x_ + vx_ * dt, minClamp, maxClamp);
      advanceGaitPhase(dt, std::max(std::abs(vx_), turnErr > 0.35f ? 55.0f * es : 0.0f), ballPlayOut_.isRunning);
    } else {
      vx_ = lerpf(vx_, 0.0f, smoothFactor(14.0f, dt));
    }
  } else {
    vx_ = lerpf(vx_, 0.0f, smoothFactor(12.0f, dt));
  }
}

void PonponStateMachine::runKickBallBehavior(float dt) {
  const float es = effScale();
  kickBallOut_ = kickBall_.step(dt, x_, width_, height_, floorY_, es, ball_, false);
  hasKickBallOut_ = true;

  if (kickBallOut_.emitSparkle) {
    emitParticle(ParticleKind::Sparkle, kickBallOut_.sparkleX, kickBallOut_.sparkleY);
  }
  if (kickBallOut_.emitHeart) {
    emitParticle(ParticleKind::Heart, x_, y_ - 122.0f * es);
  }

  if (kickBallOut_.finishedToIdle) {
    vx_ = 0.0f;
    y_ = floorY_;
    targetYaw_ = 0.0f;
    hasKickBallOut_ = false;
    transitionTo(HamsterState::Idle, 2.8f);
    return;
  }

  if (state_ != kickBallOut_.desiredPetState) {
    transitionTo(kickBallOut_.desiredPetState, 12.0f);
  }

  if (kickBallOut_.hasTargetYaw) {
    targetYaw_ = kickBallOut_.targetYaw;
  }

  if (state_ != HamsterState::Pickup && state_ != HamsterState::Drag && state_ != HamsterState::Fall) {
    y_ = floorY_;
  }

  if (kickBallOut_.hasMoveTargetX && kickBallOut_.desiredPetState == HamsterState::Walk) {
    const float rem = kickBallOut_.moveTargetX - x_;
    if (std::abs(rem) > 4.0f * es) {
      const int dir = (rem >= 0.0f) ? 1 : -1;
      const float walkYaw = static_cast<float>(dir) * kPi * 0.42f;
      const float turnErr = std::abs(normalizeAngle(walkYaw - yaw_));
      const float turnSlow = clampf(std::cos(turnErr * 0.65f), 0.16f, 1.0f);
      const float distEase = clampf(std::abs(rem) / (26.0f * es), 0.34f, 1.0f);
      const float desiredVx =
          static_cast<float>(dir) * kickBallOut_.moveSpeedPx * turnSlow * distEase * getQuadrupedReadyFactor();
      vx_ = lerpf(vx_, desiredVx, smoothFactor(11.0f, dt));
      x_ = clampf(x_ + vx_ * dt, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
      advanceGaitPhase(dt, std::max(std::abs(vx_), turnErr > 0.35f ? 55.0f * es : 0.0f), false);
    } else {
      vx_ = lerpf(vx_, 0.0f, smoothFactor(14.0f, dt));
    }
  } else {
    vx_ = lerpf(vx_, 0.0f, smoothFactor(14.0f, dt));
  }
}

void PonponStateMachine::updateBallPhysics(float dt) {
  if (!ball_.active || ball_.dragging) return;
  const float es = effScale();
  const float r = ball_.radiusPx * es;
  const BallSessionPhase phase = ballPlay_.phase;
  const bool isEntering = (phase == BallSessionPhase::BallEntering);
  const bool isExiting = (phase == BallSessionPhase::BallExiting);

  ball_.vy += kGravityPx * es * dt;
  ball_.x += ball_.vx * dt;
  ball_.y += ball_.vy * dt;
  ball_.rotZ += (ball_.vx / std::max(r, 8.0f)) * dt;
  ball_.rotX += std::abs(ball_.vx / std::max(r, 8.0f)) * 0.35f * dt;

  if (!isExiting) {
    const bool allowLeftOff = isEntering && !ballPlay_.entryRight;
    const bool allowRightOff = isEntering && ballPlay_.entryRight;
    if (!allowLeftOff && ball_.x < r + 12.0f * es) {
      ball_.x = r + 12.0f * es;
      ball_.vx = std::abs(ball_.vx) * 0.72f;
    } else if (!allowRightOff && ball_.x > width_ - r - 12.0f * es) {
      ball_.x = width_ - r - 12.0f * es;
      ball_.vx = -std::abs(ball_.vx) * 0.72f;
    }
  }

  const bool isPushingNow =
      (phase == BallSessionPhase::FinalPush) ||
      (phase == BallSessionPhase::Playing &&
       (ballPlay_.playBeat == BallPlayBeat::Nudge ||
        ballPlay_.playBeat == BallPlayBeat::PawPush));

  if (!isExiting &&
      visible_ &&
      y_ >= floorY_ - 34.0f * es &&
      ball_.y >= floorY_ - 58.0f * es) {
    const float minSep = r + (isPushingNow ? 52.0f : 60.0f) * es;
    const float dx = ball_.x - x_;
    const float absDx = std::abs(dx);
    if (absDx < minSep) {
      const float pushSign = (dx >= 0.0f) ? 1.0f : -1.0f;
      const float overlap = minSep - absDx;
      ball_.x += pushSign * std::min(overlap, 240.0f * es * dt);
      if (!isPushingNow && ball_.vx * pushSign < 35.0f * es) {
        ball_.vx = lerpf(
            ball_.vx,
            pushSign * (55.0f * es + std::abs(ball_.vx) * 0.45f),
            smoothFactor(12.0f, dt));
      }
    }
  }

  if (ball_.y >= floorY_) {
    ball_.y = floorY_;
    if (std::abs(ball_.vy) > 130.0f * es) {
      ball_.vy = -ball_.vy * 0.52f;
    } else {
      ball_.vy = 0.0f;
    }
    const float frictionRate = isExiting ? 0.35f : 1.65f;
    ball_.vx *= std::exp(-frictionRate * dt);
    if (!isExiting && std::abs(ball_.vx) < 4.0f * es) {
      ball_.vx = 0.0f;
    }
  }
}

void PonponStateMachine::emitParticle(
    ParticleKind kind,
    float x,
    float y,
    bool hasVelOverride,
    float vxOverride,
    float vyOverride,
    bool hasColorOverride,
    Vec3 colorOverride) {
  const float es = effScale();

  float maxAge = 1.5f;
  if (kind == ParticleKind::Shaving) {
    maxAge = hasVelOverride ? 0.95f : 4.5f;
  } else if (kind == ParticleKind::Zzz) {
    maxAge = 2.2f;
  } else if (kind == ParticleKind::Husk) {
    maxAge = 1.4f;
  } else if (kind == ParticleKind::Exhale) {
    maxAge = 0.95f + nextFloat01(rng_) * 0.25f;
  }

  float vx = (nextFloat01(rng_) - 0.5f) * 24.0f * es;
  float vy = 8.0f * es;
  if (hasVelOverride) {
    vx = vxOverride;
    vy = vyOverride;
  } else {
    if (kind == ParticleKind::Shaving) {
      vx = (nextFloat01(rng_) - 0.5f) * 35.0f * es;
    } else if (kind == ParticleKind::Husk) {
      vx = (nextFloat01(rng_) - 0.5f) * 90.0f * es;
    }

    if (kind == ParticleKind::Heart || kind == ParticleKind::Zzz || kind == ParticleKind::Sparkle) {
      vy = (-42.0f - nextFloat01(rng_) * 25.0f) * es;
    } else if (kind == ParticleKind::Husk) {
      vy = (-65.0f - nextFloat01(rng_) * 40.0f) * es;
    } else if (kind == ParticleKind::Exhale) {
      vy = (-18.0f - nextFloat01(rng_) * 14.0f) * es;
    }
  }

  Vec3 color = colorOverride;
  if (!hasColorOverride) {
    switch (kind) {
      case ParticleKind::Heart:
        color = kColorHeart;
        break;
      case ParticleKind::Sparkle:
        color = kColorSparkle;
        break;
      case ParticleKind::Husk:
        color = kColorHusk;
        break;
      case ParticleKind::Zzz:
        color = kColorZzzBlue;
        break;
      case ParticleKind::Shaving:
        color = kShavingPalette[nextParticleId_ % kShavingPalette.size()];
        break;
      case ParticleKind::Exhale:
      default:
        color = kColorExhaleWarm;
        break;
    }
  }

  float size = 6.0f;
  if (kind == ParticleKind::Heart) {
    size = 16.0f;
  } else if (kind == ParticleKind::Zzz) {
    size = 18.0f;
  } else if (kind == ParticleKind::Shaving) {
    size = 11.0f + nextFloat01(rng_) * 4.0f;
  } else if (kind == ParticleKind::Exhale) {
    size = 9.0f + nextFloat01(rng_) * 4.0f;
  } else if (kind == ParticleKind::Husk) {
    size = 6.0f;
  }

  float vr = (nextFloat01(rng_) - 0.5f) * 2.5f;
  if (kind == ParticleKind::Exhale) {
    vr = (nextFloat01(rng_) - 0.5f) * 0.9f;
  } else if (kind == ParticleKind::Shaving && hasVelOverride) {
    vr = (nextFloat01(rng_) - 0.5f) * 6.5f;
  }

  Particle2D p{};
  p.id = nextParticleId_++;
  p.kind = kind;
  p.x = x;
  p.y = y;
  p.vx = vx;
  p.vy = vy;
  p.size = size;
  p.alpha = (kind == ParticleKind::Exhale) ? 0.55f : 1.0f;
  p.rotation = (nextFloat01(rng_) - 0.5f) * 1.4f;
  p.vr = vr;
  p.age = 0.0f;
  p.maxAge = maxAge;
  p.color = color;

  if (particleCount_ >= SceneSnapshot::kMaxParticles) {
    for (size_t i = 1; i < SceneSnapshot::kMaxParticles; ++i) {
      particles_[i - 1] = particles_[i];
    }
    particleCount_ = SceneSnapshot::kMaxParticles - 1;
  }
  particles_[particleCount_++] = p;
}

void PonponStateMachine::updateParticles(float dt) {
  const float es = effScale();
  size_t writeIdx = 0;

  for (size_t i = 0; i < particleCount_; ++i) {
    Particle2D p = particles_[i];
    p.age += dt;
    if (p.age >= p.maxAge) {
      continue;
    }

    if (p.kind == ParticleKind::Husk) {
      p.vy += 320.0f * es * dt;
    } else if (p.kind == ParticleKind::Shaving) {
      p.vx *= std::pow(0.22f, dt);
      p.vy += 210.0f * es * dt;
      if (p.y > floorY_ + 3.0f * es) {
        p.y = floorY_ + 3.0f * es;
        p.vy = 0.0f;
        p.vx *= 0.4f;
        p.vr *= 0.3f;
      }
    } else if (p.kind == ParticleKind::Exhale) {
      p.vx *= std::pow(0.28f, dt);
      p.vy -= 10.0f * es * dt;
      p.size += 11.0f * dt;
    }

    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.rotation += p.vr * dt;

    const float u = clampf(p.age / std::max(0.01f, p.maxAge), 0.0f, 1.0f);
    p.alpha = (p.kind == ParticleKind::Exhale)
        ? (0.58f * std::sin(u * kPi) * (1.0f - u * 0.3f))
        : clampf(1.0f - u, 0.0f, 1.0f);

    particles_[writeIdx++] = p;
  }
  particleCount_ = writeIdx;
}

void PonponStateMachine::advanceGaitPhase(float dt, float speedPx, bool isFast) {
  const float strideLocal = isFast ? 0.115f : 0.092f;
  const float stridePx = std::max(6.0f, strideLocal * kBasePetHeightPx * effScale());
  gaitPhase_ += (speedPx / stridePx) * 1.45f * dt;
  if (gaitPhase_ > 1000.0f) {
    gaitPhase_ = std::fmod(gaitPhase_, kTwoPi);
  }
}

float PonponStateMachine::getQuadrupedReadyFactor() const {
  return clampf(1.0f - (pose_.upright - 0.15f) / 0.55f, 0.0f, 1.0f);
}

void PonponStateMachine::updateStateBehavior(float dt) {
  const float es = effScale();

  switch (state_) {
    case HamsterState::Idle:
    case HamsterState::Sniff:
    case HamsterState::LookAround:
    case HamsterState::Groom: {
      vx_ = 0.0f;
      if (posePref_ == PosePreference::AlwaysUpright) {
        if (state_ != HamsterState::Idle && stateTime_ >= stateDuration_) {
          transitionTo(HamsterState::Idle, 2.8f);
        }
        break;
      }

      // Break Together: calm focus holds Ponpon steady; active break runs gentle activities
      if (breakActive_ && breakPhase_ == BreakPhase::Focus && !breakPaused_) {
        if (state_ != HamsterState::Idle && stateTime_ >= stateDuration_) {
          transitionTo(HamsterState::Idle, 4.0f);
        }
        break;
      }

      if (breakActive_ && breakPhase_ == BreakPhase::Break && !breakPaused_ && breakActivitiesEnabled_) {
        breakActivityTimer_ -= dt;
        if (breakActivityTimer_ <= 0.0f) {
          breakActivityTimer_ = 4.6f + nextFloat01(rng_) * 3.2f;
          const float r = nextFloat01(rng_);
          if (r < 0.34f) {
            const float margin = 95.0f * es;
            const float span = std::max(40.0f, width_ - margin * 2.0f);
            moveTargetX_ = clampf(x_ + (nextFloat01(rng_) > 0.5f ? 1.0f : -1.0f) * (90.0f + nextFloat01(rng_) * 120.0f) * es, margin, margin + span);
            hasMoveTargetX_ = true;
            transitionTo(HamsterState::Walk, 2.8f + nextFloat01(rng_) * 1.4f);
          } else if (r < 0.62f) {
            transitionTo(HamsterState::LookAround, 2.8f);
          } else if (r < 0.84f) {
            transitionTo(HamsterState::Groom, 2.4f);
          } else {
            transitionTo(HamsterState::Sniff, 2.2f);
          }
        }
        break;
      }

      if (firstArrivalActive_) {
        if (state_ != HamsterState::Idle && stateTime_ >= stateDuration_) {
          transitionTo(HamsterState::Idle, 2.4f);
        } else if (state_ == HamsterState::Idle && firstArrivalMode_ != FirstArrivalBehaviorMode::CuriousContact) {
          firstArrivalIdleTimer_ -= dt;
          if (firstArrivalIdleTimer_ <= 0.0f) {
            firstArrivalCycleStep_ = (firstArrivalCycleStep_ + 1) % 3;
            if (firstArrivalCycleStep_ == 1) {
              transitionTo(HamsterState::LookAround, 2.6f);
              firstArrivalIdleTimer_ = 1.6f;
            } else if (firstArrivalCycleStep_ == 2) {
              transitionTo(HamsterState::Sniff, 2.1f);
              firstArrivalIdleTimer_ = 1.8f;
            } else {
              transitionTo(HamsterState::LookAround, 2.3f);
              firstArrivalIdleTimer_ = 2.0f;
            }
          }
        }
        break;
      }

      autonomous_.tick(dt);

      const float dxCursor = cursorX_ - x_;
      const float dyCursor = cursorY_ - (y_ - 60.0f * es);
      const float distCursor = std::hypot(dxCursor, dyCursor);
      if (cursorApproachCooldown_ <= 0.0f &&
          distCursor > 310.0f * es &&
          distCursor < 520.0f * es &&
          std::abs(cursorY_ - floorY_) < 130.0f * es &&
          interaction_.timeSinceCursorActivitySec > 0.85f &&
          interaction_.timeSinceCursorActivitySec < 2.8f &&
          state_ == HamsterState::Idle &&
          stateTime_ > 2.2f) {
        cursorApproachCooldown_ = 14.0f;
        const float dirSign = (dxCursor >= 0.0f) ? 1.0f : -1.0f;
        moveTargetX_ = clampf(cursorX_ - dirSign * 95.0f * es, 60.0f * es, width_ - 60.0f * es);
        hasMoveTargetX_ = true;
        transitionTo(HamsterState::Walk, 3.2f);
        break;
      }

      if (stateTime_ >= stateDuration_ || autonomous_.isReady()) {
        if (state_ != HamsterState::Idle && stateTime_ >= stateDuration_) {
          transitionTo(HamsterState::Idle, 2.5f);
        } else if (autonomous_.isReady()) {
          const AutonomousDecision decision =
              autonomous_.chooseNext(x_, width_, es, isBallSessionActive(), rng_);
          if (decision.state == HamsterState::PlayBall) {
            if (!commandPlayBall()) {
              transitionTo(HamsterState::LookAround, 2.5f);
            }
          } else {
            hasMoveTargetX_ = decision.hasTargetX;
            moveTargetX_ = decision.targetX;
            hideRight_ = decision.hideRight;
            transitionTo(decision.state, decision.durationSec);
          }
        }
      }
      break;
    }

    case HamsterState::Zoomies: {
      if (!zoomies_.active) {
        zoomies_.start(x_, yaw_, width_, es, rng_);
      }
      zoomiesOut_ = zoomies_.step(dt, width_, es, rng_);
      hasZoomiesOut_ = true;
      x_ = zoomiesOut_.x;
      y_ = floorY_ + zoomiesOut_.yOffset;
      vx_ = zoomiesOut_.vx;
      targetYaw_ = zoomiesOut_.yaw;

      if (zoomiesOut_.emitSparkle) {
        emitParticle(ParticleKind::Sparkle, x_, y_ - 95.0f * es);
      }
      if (zoomiesOut_.emitExhale) {
        const float faceDir = std::sin(yaw_);
        const float muzzleX = x_ + faceDir * 24.0f * es;
        const float muzzleY = y_ - 84.0f * es;
        for (int i = 0; i < 3; ++i) {
          const float fi = static_cast<float>(i);
          emitParticle(
              ParticleKind::Exhale,
              muzzleX + faceDir * fi * 5.0f * es + (fi - 1.0f) * 4.0f * es,
              muzzleY + (fi - 1.0f) * 3.0f * es,
              true,
              faceDir * (26.0f + fi * 11.0f) * es + (fi - 1.0f) * 7.0f * es,
              (-15.0f - fi * 8.0f) * es);
        }
      }

      if (std::abs(vx_) > 4.0f * es) {
        advanceGaitPhase(dt, std::abs(vx_), true);
      }

      if (zoomiesOut_.finished) {
        y_ = floorY_;
        vx_ = 0.0f;
        targetYaw_ = 0.0f;
        hasZoomiesOut_ = false;
        transitionTo(HamsterState::Idle, 2.6f);
      }
      break;
    }

    case HamsterState::Walk:
    case HamsterState::Run: {
      const bool isFast = (state_ == HamsterState::Run);
      const float baseSpeed = isFast ? kRunSpeedPx : kWalkSpeedPx;

      if (!hasMoveTargetX_) {
        moveTargetX_ = (x_ < width_ * 0.5f) ? (width_ - 90.0f * es) : (90.0f * es);
        hasMoveTargetX_ = true;
      }

      const float dx = moveTargetX_ - x_;
      if (std::abs(dx) < 14.0f * es) {
        vx_ = 0.0f;
        hasMoveTargetX_ = false;
        turnGoalYaw_ = 0.0f;
        transitionTo(HamsterState::Turn, 0.48f);
        targetYaw_ = 0.0f;
      } else {
        const float dir = (dx >= 0.0f) ? 1.0f : -1.0f;
        const float walkYaw = dir * (kPi * 0.42f);
        const float turnErr = std::abs(normalizeAngle(walkYaw - yaw_));
        const float turnSlow = clampf(std::cos(turnErr * 0.45f), 0.25f, 1.0f);
        vx_ = dir * baseSpeed * turnSlow * es * getQuadrupedReadyFactor();
        x_ = clampf(x_ + vx_ * dt, 18.0f * dpiScale_, width_ - 18.0f * dpiScale_);
        targetYaw_ = walkYaw;
        advanceGaitPhase(
            dt,
            std::max(std::abs(vx_), turnErr > 0.35f ? 65.0f * es : 0.0f),
            isFast);
      }

      if (stateTime_ >= stateDuration_) {
        vx_ = 0.0f;
        hasMoveTargetX_ = false;
        turnGoalYaw_ = 0.0f;
        transitionTo(HamsterState::Turn, 0.48f);
        targetYaw_ = 0.0f;
      }
      break;
    }

    case HamsterState::Turn: {
      vx_ = 0.0f;
      targetYaw_ = turnGoalYaw_;
      if (stateTime_ >= stateDuration_ &&
          std::abs(normalizeAngle(targetYaw_ - yaw_)) < 0.08f) {
        transitionTo(HamsterState::Idle, 2.8f);
      }
      break;
    }

    case HamsterState::Eat: {
      vx_ = 0.0f;
      targetYaw_ = 0.0f;
      if (stateTime_ >= stateDuration_) {
        transitionTo(HamsterState::Idle, 2.6f);
      }
      break;
    }

    case HamsterState::Sleep: {
      vx_ = 0.0f;
      const SleepTickResult sleepTick = sleep_.tickSleeping(dt);
      if (sleepTick.spawnDigBurst) {
        for (int i = 0; i < 8; ++i) {
          const float side = (i % 2 == 0) ? -1.0f : 1.0f;
          const float kickVx = side * (38.0f + nextFloat01(rng_) * 68.0f) * es;
          const float kickVy = (-55.0f - nextFloat01(rng_) * 65.0f) * es;
          emitParticle(
              ParticleKind::Shaving,
              x_ + side * (12.0f + nextFloat01(rng_) * 24.0f) * es,
              floorY_ - (6.0f + nextFloat01(rng_) * 14.0f) * es,
              true,
              kickVx,
              kickVy);
        }
      }
      if (sleepTick.spawnShavings) {
        for (int i = 0; i < 10; ++i) {
          emitParticle(
              ParticleKind::Shaving,
              x_ + (nextFloat01(rng_) - 0.5f) * 86.0f * es,
              floorY_ - nextFloat01(rng_) * 16.0f * es);
        }
      }
      if (sleepTick.spawnZ) {
        emitParticle(
            ParticleKind::Zzz,
            x_ + (26.0f + (sleepTick.zAlt ? 16.0f : 0.0f)) * es,
            y_ - (78.0f + (sleepTick.zAlt ? 14.0f : 0.0f)) * es,
            false,
            0.0f,
            0.0f,
            true,
            sleepTick.zAlt ? kColorZzzLight : kColorZzzBlue);
      }
      if (sleepTick.spawnBreath) {
        const float noseDir = std::sin(yaw_ + pose_.headYaw);
        const float noseX = x_ + noseDir * 24.0f * es + 10.0f * es;
        const float noseY = y_ - 24.0f * es;
        emitParticle(
            ParticleKind::Exhale,
            noseX,
            noseY,
            true,
            6.0f * es,
            -8.0f * es,
            true,
            kColorExhaleBlue);
      }
      break;
    }

    case HamsterState::Wake: {
      vx_ = 0.0f;
      targetYaw_ = 0.0f;
      if (pendingHugAfterWake_ && stateTime_ >= 0.78f) {
        if (interaction_.getLastZone() == PetRegion::ChestBelly ||
            interaction_.getChestAwaySec() < 0.35f) {
          pendingHugAfterWake_ = false;
          startHugAffection();
          break;
        }
        pendingHugAfterWake_ = false;
      }
      if (stateTime_ >= stateDuration_) {
        transitionTo(HamsterState::Idle, 2.8f);
      }
      break;
    }

    case HamsterState::Pet: {
      vx_ = 0.0f;
      if (hugPhase_ == HugAffectionPhase::None) {
        targetYaw_ = 0.0f;
        if ((!cursorInsidePet_ && stateTime_ > 0.7f) || stateTime_ >= stateDuration_) {
          petRegion_ = PetRegion::None;
          transitionTo(HamsterState::Idle, 2.8f);
        }
      }
      break;
    }

    case HamsterState::Flinch:
    case HamsterState::Greet: {
      vx_ = 0.0f;
      targetYaw_ = 0.0f;
      if (stateTime_ >= stateDuration_) {
        transitionTo(HamsterState::Idle, 2.8f);
      }
      break;
    }

    case HamsterState::Pickup:
    case HamsterState::Drag: {
      targetYaw_ = 0.0f;
      break;
    }

    case HamsterState::Fall: {
      vy_ += kGravityPx * es * dt;
      x_ = clampf(x_ + vx_ * dt, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
      vx_ *= std::pow(0.25f, dt);
      y_ += vy_ * dt;
      if (y_ >= floorY_) {
        y_ = floorY_;
        vy_ = 0.0f;
        vx_ = 0.0f;
        squashVel_ = 2.4f;
        transitionTo(HamsterState::Land, 0.42f);
        if (manualDropPendingLand_) {
          manualDropPendingLand_ = false;
          ++committedManualDropSessionId_;
          committedManualDropX_ = x_;
          committedManualDropY_ = y_;
        }
      }
      break;
    }

    case HamsterState::Land: {
      vx_ = 0.0f;
      if (stateTime_ >= stateDuration_) {
        transitionTo(HamsterState::Idle, 2.5f);
      }
      break;
    }

    case HamsterState::Hide: {
      const float edgeX = hideRight_
          ? (width_ - kHidePeekOffsetPx * es)
          : (kHidePeekOffsetPx * es);
      const float dx = edgeX - x_;
      if (std::abs(dx) > 8.0f * es) {
        const float dir = (dx >= 0.0f) ? 1.0f : -1.0f;
        const float speed = kWalkSpeedPx * es * getQuadrupedReadyFactor();
        vx_ = dir * speed;
        x_ += vx_ * dt;
        targetYaw_ = dir * (kPi * 0.5f);
        advanceGaitPhase(dt, speed, false);
      } else {
        vx_ = 0.0f;
        targetYaw_ = hideRight_ ? (kPi * 0.70f) : (-kPi * 0.70f);
        transitionTo(HamsterState::Peek, 4.8f);
      }
      break;
    }

    case HamsterState::Peek: {
      vx_ = 0.0f;
      const float basePeekYaw = hideRight_ ? (kPi * 0.70f) : (-kPi * 0.70f);
      targetYaw_ = basePeekYaw + std::sin(stateTime_ * 1.4f) * 0.06f;
      if (stateTime_ >= stateDuration_) {
        moveTargetX_ = clampf(
            width_ * (hideRight_ ? 0.75f : 0.25f),
            80.0f * es,
            width_ - 80.0f * es);
        hasMoveTargetX_ = true;
        transitionTo(HamsterState::Walk, 3.2f);
      }
      break;
    }

    case HamsterState::PlayBall: {
      const float dx = ball_.x - x_;
      if (std::abs(dx) > 82.0f * es) {
        const float dir = (dx >= 0.0f) ? 1.0f : -1.0f;
        const float speed = kWalkSpeedPx * 1.3f * es * getQuadrupedReadyFactor();
        vx_ = dir * speed;
        x_ = clampf(x_ + vx_ * dt, 24.0f * dpiScale_, width_ - 24.0f * dpiScale_);
        targetYaw_ = dir * (kPi * 0.42f);
        advanceGaitPhase(dt, speed, false);
      } else {
        vx_ = 0.0f;
        const float nudgeDir = (x_ < width_ * 0.5f) ? 1.0f : -1.0f;
        ball_.vx = nudgeDir * (190.0f + nextFloat01(rng_) * 90.0f) * es;
        ball_.vy = -140.0f * es;
        emitParticle(ParticleKind::Sparkle, ball_.x, ball_.y - 26.0f * es);
        transitionTo(HamsterState::Idle, 2.4f);
        targetYaw_ = 0.0f;
      }
      break;
    }

    default:
      break;
  }
}

void PonponStateMachine::updatePoseAndOrientation(float dt) {
  const float es = effScale();
  const SeedEntity* trackedSeed = feeding_.getActiveTargetSeed();

  EyeUpdateInput eyeIn{};
  eyeIn.dt = dt;
  eyeIn.state = state_;
  eyeIn.stateTime = stateTime_;
  eyeIn.totalTime = totalTime_;
  eyeIn.petX = x_;
  eyeIn.petY = y_;
  eyeIn.petYaw = yaw_;
  eyeIn.petScale = es;
  eyeIn.headPosY = pose_.headPos.y;
  eyeIn.headPosZ = pose_.headPos.z;
  eyeIn.cursorX = cursorX_;
  eyeIn.cursorY = cursorY_;
  eyeIn.cursorInsidePet = cursorInsidePet_;
  eyeIn.cursorIdleSec = interaction_.timeSinceCursorActivitySec;

  if (trackedSeed) {
    eyeIn.hasActiveSeed = true;
    eyeIn.activeSeedX = trackedSeed->x;
    eyeIn.activeSeedY = trackedSeed->y;
    eyeIn.activeSeedDragged = trackedSeed->dragging;
    eyeIn.activeSeedEatenProgress = trackedSeed->eatenProgress;
  }
  eyeIn.seedHandoverProgress = seedHandoverProgress_;
  eyeIn.feedingPhase = feedingPhase_;
  eyeIn.feedingPhaseTime = feedingPhaseTime_;

  eyeIn.ballX = ball_.x;
  eyeIn.ballY = ball_.y;
  eyeIn.ballZ = ball_.wz;
  eyeIn.ballActive = ball_.active;
  eyeIn.ballSessionPhase = ballPlay_.phase;
  eyeIn.ballPhaseTime = ballPlay_.phaseTime;
  eyeIn.kickBallPhase = kickBall_.phase;
  eyeIn.kickBallPhaseTime = kickBall_.phaseTime;

  eyeIn.sleepInactivitySec = sleep_.inactivitySec;
  eyeIn.hugPhase = hugPhase_;
  eyeIn.hugPhaseTime = hugPhaseTime_;
  eyeIn.hugActiveRubbing = (hugRubbingTimer_ > 0.0f);
  eyeIn.zoomiesPhase = hasZoomiesOut_ ? zoomiesOut_.phase : ZoomiesPhase::Idle;
  eyeIn.zoomiesHeadYaw = hasZoomiesOut_ ? zoomiesOut_.headYawLead : 0.0f;
  eyeIn.zoomiesRecoveryStep = hasZoomiesOut_ ? zoomiesOut_.recoveryStep : ZoomiesRecoveryStep::Steady;
  eyeIn.dragVx = dragSmoothedVx_;

  const EyeControlOutput eyeCtrl = eyes_.update(eyeIn, rng_);

  if (state_ == HamsterState::Idle &&
      feedingPhase_ == FeedingPhase::None &&
      eyeCtrl.hasRequestedBodyTurnYaw) {
    turnGoalYaw_ = eyeCtrl.requestedBodyTurnYaw;
    eyes_.resetReorientDwell();
    transitionTo(HamsterState::Turn, 0.58f);
    targetYaw_ = turnGoalYaw_;
  }

  // Smooth horizontal yaw turning with step-cadence modulation
  const float prevYaw = yaw_;
  const float desiredYaw = targetYaw_;
  const bool isGrounded =
      (y_ >= floorY_ - 2.0f * dpiScale_) &&
      (state_ != HamsterState::Pickup && state_ != HamsterState::Drag &&
       state_ != HamsterState::Fall && state_ != HamsterState::Sleep);
  const bool isMovingLinearly =
      ((state_ == HamsterState::Walk || state_ == HamsterState::Hide ||
        state_ == HamsterState::PlayBall) &&
       std::abs(vx_) > 6.0f * es) ||
      (state_ == HamsterState::Run) ||
      (state_ == HamsterState::Zoomies);
  const float yawRate = (state_ == HamsterState::Zoomies)
      ? 18.0f
      : (state_ == HamsterState::KickBall
             ? 11.0f
             : ((ballPlay_.isActive() && !ballPlay_.isCommittedToEdgeExit())
                    ? 6.6f
                    : (state_ == HamsterState::Turn ? 7.2f : 9.0f)));
  const float lerpedYaw = lerpAngle(yaw_, desiredYaw, smoothFactor(yawRate, dt));
  const float stepCadenceMul = (isGrounded && !isMovingLinearly && state_ != HamsterState::Zoomies)
      ? (0.62f + 0.76f * std::abs(std::sin(turnStepPhase_)))
      : 1.0f;
  const float baseMaxStep = (isGrounded && !isMovingLinearly ? 3.8f : 6.2f) * dt;
  if (state_ == HamsterState::Zoomies) {
    yaw_ = lerpedYaw;
  } else {
    const float maxYawStep = baseMaxStep * stepCadenceMul;
    const float clampedStep = clampf(normalizeAngle(lerpedYaw - prevYaw), -maxYawStep, maxYawStep);
    yaw_ = normalizeAngle(prevYaw + clampedStep);
  }

  const float deltaYaw = normalizeAngle(yaw_ - prevYaw);
  if (isGrounded && !isMovingLinearly && std::abs(deltaYaw) > 0.0005f) {
    if (turnActivity_ <= 0.04f) {
      turnStepPhase_ = kPi * 0.5f;
    }
    lastTurnDir_ = (deltaYaw >= 0.0f) ? 1.0f : -1.0f;
    turnStepPhase_ += (std::abs(deltaYaw) / kTurnStepArcRad) * kPi;
    if (turnStepPhase_ > 1000.0f) {
      turnStepPhase_ = std::fmod(turnStepPhase_, kTwoPi);
    }
    turnActivity_ = lerpf(turnActivity_, 1.0f, smoothFactor(24.0f, dt));
  } else {
    turnActivity_ = lerpf(turnActivity_, 0.0f, smoothFactor(12.0f, dt));
  }

  // Drag pendulum swing + zoomies turn banking + forward running pitch
  const bool isPicked = (state_ == HamsterState::Pickup || state_ == HamsterState::Drag);
  const float wiggleTilt = isPicked ? (std::sin(totalTime_ * 11.8f) * 0.045f) : 0.0f;
  const float targetTilt = isPicked
      ? clampf(-dragSmoothedVx_ / std::max(300.0f, 1050.0f * es) + wiggleTilt, -0.32f, 0.32f)
      : ((state_ == HamsterState::Zoomies && hasZoomiesOut_) ? zoomiesOut_.tilt : 0.0f);
  const float targetPitch = (state_ == HamsterState::Zoomies && hasZoomiesOut_)
      ? zoomiesOut_.pitch
      : (state_ == HamsterState::Run ? 0.09f : (state_ == HamsterState::Fall ? 0.14f : 0.0f));
  tilt_ = lerpf(tilt_, targetTilt, smoothFactor(isPicked ? 12.5f : 10.0f, dt));
  pitch_ = lerpf(pitch_, targetPitch, smoothFactor(11.0f, dt));

  // Build desired target pose for current state
  HamsterPose targetPose{};
  const float t = totalTime_;

  switch (state_) {
    case HamsterState::Zoomies: {
      if (!hasZoomiesOut_ || zoomiesOut_.phase == ZoomiesPhase::Excited) {
        const HamsterPose quad = createQuadrupedPose();
        const HamsterPose up = createUprightPose();
        const float upFrac = hasZoomiesOut_ ? zoomiesOut_.upright : 0.2f;
        targetPose = lerpPoseAccurate(quad, up, upFrac);
        targetPose.headYaw = (hasZoomiesOut_ ? zoomiesOut_.headYawLead : 0.0f) + eyeCtrl.headYawOffset * 0.35f;
        targetPose.headPitch += (hasZoomiesOut_ ? zoomiesOut_.headPitchOffset : 0.08f);
        targetPose.earTwitchL = hasZoomiesOut_ ? zoomiesOut_.earPerk : 0.12f;
        targetPose.earTwitchR = hasZoomiesOut_ ? zoomiesOut_.earPerk : 0.12f;
      } else if (zoomiesOut_.phase == ZoomiesPhase::Pausing) {
        targetPose = lerpPoseAccurate(createQuadrupedPose(), createUprightPose(), zoomiesOut_.upright);
        targetPose.headYaw = zoomiesOut_.headYawLead;
        targetPose.headPitch = zoomiesOut_.headPitchOffset;
        targetPose.sniffBob = zoomiesOut_.sniffBob;
        targetPose.earTwitchL = zoomiesOut_.earPerk;
        targetPose.earTwitchR = -zoomiesOut_.earPerk * 0.7f;
      } else if (zoomiesOut_.phase == ZoomiesPhase::Recovering) {
        if (zoomiesOut_.recoveryStep == ZoomiesRecoveryStep::Groom) {
          targetPose = createGroomingPose(t);
        } else if (zoomiesOut_.recoveryStep == ZoomiesRecoveryStep::Exhale) {
          targetPose = createUprightPose();
          const float eu = clampf(zoomiesOut_.exhaleProgress, 0.0f, 1.0f);
          const float sighOut = (eu >= 0.24f) ? std::sin(((eu - 0.24f) / 0.76f) * kPi) : 0.0f;
          const float cheekWave = (eu < 0.24f)
              ? std::sin((eu / 0.24f) * kPi * 0.5f)
              : (1.0f - std::pow((eu - 0.24f) / 0.76f, 1.35f));
          const float shoulderRelax = 0.016f * sighOut;
          targetPose.headYaw = zoomiesOut_.headYawLead + eyeCtrl.headYawOffset * 0.2f;
          targetPose.headPitch = zoomiesOut_.headPitchOffset + eyeCtrl.headPitchOffset * 0.2f;
          targetPose.cheekPuff += 0.14f * cheekWave;
          targetPose.sniffBob = 0.0f;
          targetPose.earTwitchL = zoomiesOut_.earPerk;
          targetPose.earTwitchR = zoomiesOut_.earPerk * 0.92f;
          targetPose.frontPawL.y -= shoulderRelax;
          targetPose.frontPawL.z += 0.01f * sighOut;
          targetPose.frontPawR.y -= shoulderRelax;
          targetPose.frontPawR.z += 0.01f * sighOut;
        } else {
          targetPose = createUprightPose();
          targetPose.headYaw = zoomiesOut_.headYawLead + eyeCtrl.headYawOffset * 0.35f;
          targetPose.headPitch = zoomiesOut_.headPitchOffset + eyeCtrl.headPitchOffset * 0.35f;
          targetPose.sniffBob = zoomiesOut_.sniffBob;
          targetPose.earTwitchL = 0.06f * std::sin(t * 4.0f);
          targetPose.earTwitchR = -0.06f * std::sin(t * 4.0f);
        }
      } else {
        const HamsterPose quad = createQuadrupedPose();
        const HamsterPose runPose = applyZoomiesRunGait(
            quad, gaitPhase_, zoomiesOut_.speedNorm, zoomiesOut_.spineFlex, zoomiesOut_.hopAirFactor);
        targetPose = (zoomiesOut_.upright > 0.03f)
            ? lerpPoseAccurate(runPose, createUprightPose(), zoomiesOut_.upright)
            : runPose;
        targetPose.headYaw = zoomiesOut_.headYawLead;
        targetPose.headPitch += zoomiesOut_.headPitchOffset;
        targetPose.earTwitchL = zoomiesOut_.earPerk * std::cos(gaitPhase_ * 0.5f);
        targetPose.earTwitchR = zoomiesOut_.earPerk * std::sin(gaitPhase_ * 0.5f);
      }
      break;
    }

    case HamsterState::Walk:
    case HamsterState::Run:
    case HamsterState::Hide:
    case HamsterState::PlayBall: {
      const bool isFast = (state_ == HamsterState::Run);
      const HamsterPose quad = createQuadrupedPose();
      const bool isPivotingInPlace = (state_ == HamsterState::Walk && std::abs(vx_) < 6.0f * es);
      const float gaitIntensity = isPivotingInPlace ? 0.0f : (isFast ? 1.4f : (state_ == HamsterState::PlayBall ? 1.05f : 1.0f));
      targetPose = (gaitIntensity > 0.02f)
          ? applyQuadrupedGait(quad, gaitPhase_, gaitIntensity, isFast)
          : quad;
      const float lean = (state_ == HamsterState::PlayBall && hasBallPlayOut_) ? ballPlayOut_.nudgeLean : 0.0f;
      const float leanFwd = std::max(0.0f, lean);
      if (leanFwd > 0.01f) {
        targetPose.squash = 0.03f * leanFwd;
        targetPose.chestPos.z += 0.045f * leanFwd;
        targetPose.chestPos.y -= 0.014f * leanFwd;
        targetPose.headPos.z += 0.075f * leanFwd;
        targetPose.headPos.y -= 0.024f * leanFwd;
        targetPose.headPitch += -0.14f * leanFwd + eyeCtrl.headPitchOffset * 0.35f;
        targetPose.headYaw = eyeCtrl.headYawOffset * 0.45f;
        targetPose.torsoPitch = 0.14f * leanFwd;
      }
      break;
    }

    case HamsterState::KickBall: {
      KickPoseParams kp{};
      kp.phase = hasKickBallOut_ ? kickBallOut_.kickPosePhase : KickPosePhase::Recover;
      kp.progress = hasKickBallOut_ ? kickBallOut_.kickPoseProgress : 0.0f;
      kp.kickSide = hasKickBallOut_ ? kickBallOut_.kickSide : kickBall_.kickSide;
      kp.lookYaw = eyeCtrl.headYawOffset;
      kp.lookPitch = eyeCtrl.headPitchOffset;
      kp.lookRoll = eyeCtrl.headRollOffset;
      kp.neckYaw = eyeCtrl.neckYaw;
      kp.neckPitch = eyeCtrl.neckPitch;
      kp.earReactL = eyeCtrl.earReactL;
      kp.earReactR = eyeCtrl.earReactR;
      targetPose = createKickPose(kp);
      break;
    }

    case HamsterState::Peek: {
      targetPose = createQuadrupedPose();
      const float wiggleX = std::sin(t * 4.5f) * 0.010f;
      const float crouchDrop = 0.008f + 0.004f * std::sin(t * 3.0f);
      targetPose.rumpPos.x += wiggleX;
      targetPose.rumpPos.y -= crouchDrop;
      targetPose.rumpRadius.x += 0.012f;
      targetPose.rumpRadius.y -= 0.006f;
      targetPose.hindPawL = {-0.150f, 0.018f, -0.185f};
      targetPose.hindPawR = {0.150f, 0.018f, -0.185f};
      targetPose.tailPos.x += wiggleX * 1.2f;
      targetPose.tailPos.y -= crouchDrop * 0.6f;
      targetPose.tailDir = {
          std::sin(t * 7.5f) * 0.014f,
          0.014f + std::sin(t * 5.0f) * 0.007f,
          -0.024f};
      break;
    }

    case HamsterState::Turn: {
      targetPose = createUprightPose();
      targetPose.headYaw = eyeCtrl.headYawOffset * 0.75f;
      targetPose.headPitch = eyeCtrl.headPitchOffset * 0.75f;
      targetPose.headRoll = eyeCtrl.headRollOffset * 0.65f;
      targetPose.neckYaw = eyeCtrl.neckYaw * 0.75f;
      targetPose.neckPitch = eyeCtrl.neckPitch * 0.75f;
      targetPose.torsoYaw = eyeCtrl.torsoYaw * 0.65f;
      targetPose.torsoPitch = eyeCtrl.torsoPitch * 0.65f;
      targetPose.torsoRoll = eyeCtrl.torsoRoll * 0.65f;
      break;
    }

    case HamsterState::Sniff: {
      const HamsterPose quad = createQuadrupedPose();
      const HamsterPose up = createUprightPose();
      const float quadBias = hasBallPlayOut_ ? ballPlayOut_.quadrupedPlayBias : 0.0f;
      targetPose = (quadBias > 0.05f) ? lerpPoseAccurate(up, quad, clampf(quadBias * 0.92f, 0.0f, 1.0f)) : up;
      const float noticingBoost =
          (feedingPhase_ == FeedingPhase::Noticing)
              ? 1.0f
              : (hasBallPlayOut_ ? ballPlayOut_.sniffBoost : 0.0f);
      const float lean = hasBallPlayOut_ ? ballPlayOut_.nudgeLean : 0.0f;
      const float squashAdd = hasBallPlayOut_ ? ballPlayOut_.crouchSquash : 0.0f;
      const float bodyShift = noticingBoost * 0.014f + lean * 0.035f;

      targetPose.squash = noticingBoost * 0.022f + squashAdd;
      targetPose.chestPos.z += bodyShift;
      targetPose.headPos.z += bodyShift * 1.45f;
      targetPose.headPos.y -= quadBias * 0.018f;
      targetPose.headYaw = eyeCtrl.headYawOffset * (quadBias > 0.5f ? 0.72f : 1.0f);
      targetPose.headPitch = (quadBias > 0.5f ? -0.10f : 0.0f) +
                             eyeCtrl.headPitchOffset +
                             0.045f * std::sin(t * 15.0f);
      targetPose.headRoll = eyeCtrl.headRollOffset * 0.85f;
      targetPose.neckYaw = eyeCtrl.neckYaw * (quadBias > 0.5f ? 0.7f : 1.0f);
      targetPose.neckPitch = eyeCtrl.neckPitch;
      targetPose.torsoYaw = eyeCtrl.torsoYaw * (quadBias > 0.5f ? 0.65f : 1.0f);
      targetPose.torsoPitch = eyeCtrl.torsoPitch + lean * 0.10f;
      targetPose.torsoRoll = eyeCtrl.torsoRoll;
      targetPose.sniffBob = std::sin(t * (16.0f + noticingBoost * 4.0f));
      targetPose.earTwitchL = (0.10f + noticingBoost * 0.05f) * std::sin(t * 9.0f) + eyeCtrl.earReactL;
      targetPose.earTwitchR = (0.10f + noticingBoost * 0.05f) * std::cos(t * 8.0f) + eyeCtrl.earReactR;
      if (trackedSeed && trackedSeed->dragging) {
        targetPose.frontPawL = {-0.11f, 0.41f, 0.22f};
        targetPose.frontPawR = {0.11f, 0.41f, 0.22f};
      }
      break;
    }

    case HamsterState::LookAround: {
      targetPose = createUprightPose();
      targetPose.headYaw = 0.36f * std::sin(stateTime_ * 2.1f) + eyeCtrl.headYawOffset * 0.35f;
      targetPose.headPitch = 0.05f * std::cos(stateTime_ * 1.7f) + eyeCtrl.headPitchOffset * 0.35f;
      targetPose.headRoll = eyeCtrl.headRollOffset * 0.4f;
      targetPose.neckYaw = eyeCtrl.neckYaw * 0.45f;
      targetPose.neckPitch = eyeCtrl.neckPitch * 0.45f;
      targetPose.earTwitchL = 0.10f * std::sin(t * 4.5f) + eyeCtrl.earReactL;
      targetPose.earTwitchR = -0.10f * std::sin(t * 4.5f) + eyeCtrl.earReactR;
      break;
    }

    case HamsterState::Groom: {
      targetPose = createGroomingPose(t);
      break;
    }

    case HamsterState::Eat: {
      if (feedingPhase_ == FeedingPhase::Inspecting) {
        targetPose = createInspectingPose(t, eyeCtrl.headYawOffset);
        targetPose.headPitch += eyeCtrl.headPitchOffset * 0.45f;
        targetPose.headRoll = eyeCtrl.headRollOffset * 0.65f;
        targetPose.neckYaw = eyeCtrl.neckYaw;
        targetPose.neckPitch = eyeCtrl.neckPitch * 0.6f;
        targetPose.torsoYaw = eyeCtrl.torsoYaw;
        targetPose.torsoPitch = eyeCtrl.torsoPitch * 0.5f;
        targetPose.torsoRoll = eyeCtrl.torsoRoll;
      } else if (feedingPhase_ == FeedingPhase::PickingUp) {
        const float p = clampf(feedingPhaseTime_ / std::max(0.1f, feedingPhaseDuration_), 0.0f, 1.0f);
        targetPose = createPickingUpPose(p, pickupSeedLocalPos_, pickupSeedStartRot_);
      } else if (feedingPhase_ == FeedingPhase::Holding) {
        targetPose = createHoldingPose(feedingPhaseTime_);
      } else if (feedingPhase_ == FeedingPhase::Finishing) {
        const float fp = clampf(feedingPhaseTime_ / std::max(0.1f, feedingPhaseDuration_), 0.0f, 1.0f);
        targetPose = createFinishingPose(fp, t);
      } else if (feedingPhase_ == FeedingPhase::Satisfied ||
                 feedingPhase_ == FeedingPhase::Returning) {
        targetPose = createSatisfiedPose(t);
        targetPose.headYaw = eyeCtrl.headYawOffset * 0.85f;
        targetPose.headPitch += eyeCtrl.headPitchOffset * 0.55f;
        targetPose.headRoll = eyeCtrl.headRollOffset * 0.65f;
        targetPose.neckYaw = eyeCtrl.neckYaw * 0.75f;
        targetPose.neckPitch = eyeCtrl.neckPitch * 0.6f;
        targetPose.torsoYaw = eyeCtrl.torsoYaw * 0.5f;
      } else {
        const SeedEntity* eatingSeed = feeding_.getEatingSeed();
        targetPose = createEatingPose(feedingPhaseTime_, eatingSeed ? eatingSeed->eatenProgress : 0.0f);
      }
      break;
    }

    case HamsterState::Sleep: {
      targetPose = createSleepPose();
      break;
    }

    case HamsterState::Pet: {
      if (hugPhase_ != HugAffectionPhase::None) {
        const float hp = clampf(hugPhaseTime_ / std::max(0.08f, hugPhaseDuration_), 0.0f, 1.0f);
        HugPoseParams hpParams{};
        hpParams.phase = hugPhase_;
        hpParams.progress = hp;
        hpParams.time = t;
        hpParams.wiggleTime = hugWiggleTime_;
        hpParams.variation = hugVariationSeed_;
        hpParams.lookYaw = eyeCtrl.headYawOffset;
        hpParams.lookPitch = eyeCtrl.headPitchOffset;
        hpParams.lookRoll = eyeCtrl.headRollOffset;
        hpParams.neckYaw = eyeCtrl.neckYaw;
        hpParams.neckPitch = eyeCtrl.neckPitch;
        hpParams.torsoYaw = eyeCtrl.torsoYaw;
        hpParams.torsoPitch = eyeCtrl.torsoPitch;
        hpParams.torsoRoll = eyeCtrl.torsoRoll;
        hpParams.earReactL = eyeCtrl.earReactL;
        hpParams.earReactR = eyeCtrl.earReactR;
        hpParams.targetPetRegion = petRegion_;
        targetPose = createHugAffectionPose(hpParams);
      } else {
        targetPose = createPettingPose(t, eyeCtrl.headYawOffset, petRegion_);
        targetPose.neckYaw = eyeCtrl.neckYaw * 0.65f;
        targetPose.torsoYaw = eyeCtrl.torsoYaw * 0.45f;
      }
      break;
    }

    case HamsterState::Flinch: {
      targetPose = createUprightPose();
      targetPose.headPitch = 0.08f;
      targetPose.headYaw = eyeCtrl.headYawOffset * 0.5f;
      targetPose.neckYaw = eyeCtrl.neckYaw * 0.4f;
      targetPose.frontPawL = {-0.15f, 0.43f, 0.22f};
      targetPose.frontPawR = {0.15f, 0.43f, 0.22f};
      break;
    }

    case HamsterState::Pickup:
    case HamsterState::Drag:
    case HamsterState::Fall: {
      DanglePoseOptions opt{};
      opt.state = state_;
      opt.stateTime = stateTime_;
      opt.dragVx = dragSmoothedVx_;
      targetPose = createDanglePose(t, opt);
      break;
    }

    case HamsterState::Greet: {
      targetPose = createUprightPose();
      targetPose.headYaw = eyeCtrl.headYawOffset * 0.85f;
      targetPose.headPitch = eyeCtrl.headPitchOffset * 0.75f;
      targetPose.headRoll = 0.12f * std::sin(stateTime_ * 7.0f);
      targetPose.neckYaw = eyeCtrl.neckYaw * 0.7f;
      targetPose.neckPitch = eyeCtrl.neckPitch * 0.6f;
      targetPose.torsoYaw = eyeCtrl.torsoYaw * 0.55f;
      targetPose.frontPawL = {-0.13f, 0.44f + 0.04f * std::sin(stateTime_ * 12.0f), 0.22f};
      targetPose.frontPawR = {0.13f, 0.44f - 0.04f * std::sin(stateTime_ * 12.0f), 0.22f};
      break;
    }

    case HamsterState::Idle:
    case HamsterState::Wake:
    case HamsterState::Land:
    default: {
      const HamsterPose quad = createQuadrupedPose();
      const HamsterPose up = createUprightPose();
      const float swipe = hasBallPlayOut_ ? ballPlayOut_.pawSwipeAmount : 0.0f;
      const int swipeSide = hasBallPlayOut_ ? ballPlayOut_.pawSwipeSide : 1;
      const float quadBias = hasBallPlayOut_ ? ballPlayOut_.quadrupedPlayBias : 0.0f;
      const float lean = hasBallPlayOut_ ? ballPlayOut_.nudgeLean : 0.0f;
      const float crouchSquash = hasBallPlayOut_ ? ballPlayOut_.crouchSquash : 0.0f;
      const float hopAir = (hasBallPlayOut_ && ballPlayOut_.ballHopOffsetY < -es)
          ? clampf(-ballPlayOut_.ballHopOffsetY / (14.0f * es), 0.0f, 1.0f)
          : 0.0f;

      const float playUprightBlend = (swipe > 0.02f) ? (0.24f * swipe + 0.08f) : 0.10f;
      targetPose = (quadBias > 0.05f)
          ? lerpPoseAccurate(up, lerpPoseAccurate(quad, up, playUprightBlend), clampf(quadBias, 0.0f, 1.0f))
          : up;
      const float sleepTilt = (eyeCtrl.mood == EmotionMood::Sleepy) ? -0.08f : 0.0f;

      targetPose.squash = crouchSquash - 0.04f * hopAir + std::abs(lean) * 0.025f;
      targetPose.chestPos.z += lean * 0.045f;
      targetPose.chestPos.y += -crouchSquash * 0.18f + std::max(0.0f, lean) * -0.012f;
      targetPose.headPos.z += lean * 0.068f;
      targetPose.headPos.y += -crouchSquash * 0.22f - std::max(0.0f, lean) * 0.018f;
      const float hungryPitch = (firstArrivalActive_ && firstArrivalMode_ == FirstArrivalBehaviorMode::Hungry) ? -0.055f : 0.0f;
      targetPose.headYaw = eyeCtrl.headYawOffset * (quadBias > 0.5f ? 0.72f : 1.0f);
      targetPose.headPitch = eyeCtrl.headPitchOffset + sleepTilt + hungryPitch - 0.06f * hopAir -
                             std::max(0.0f, lean) * 0.12f - (quadBias > 0.5f ? 0.08f : 0.0f);
      targetPose.headRoll = eyeCtrl.headRollOffset;
      targetPose.neckYaw = eyeCtrl.neckYaw * (quadBias > 0.5f ? 0.75f : 1.0f);
      targetPose.neckPitch = eyeCtrl.neckPitch;
      targetPose.torsoYaw = eyeCtrl.torsoYaw * (quadBias > 0.5f ? 0.70f : 1.0f) -
                            swipe * static_cast<float>(swipeSide) * 0.14f;
      targetPose.torsoPitch = eyeCtrl.torsoPitch + lean * 0.13f + swipe * 0.08f;
      targetPose.torsoRoll = eyeCtrl.torsoRoll + swipe * static_cast<float>(swipeSide) * 0.06f;
      targetPose.earTwitchL = 0.05f * std::sin(t * 2.3f) + eyeCtrl.earReactL + 0.10f * hopAir;
      targetPose.earTwitchR = 0.05f * std::cos(t * 1.9f) + eyeCtrl.earReactR + 0.10f * hopAir;

      if (swipe > 0.02f && swipeSide < 0) {
        targetPose.frontPawL.x += 0.04f * swipe;
        targetPose.frontPawL.y = lerpf(targetPose.frontPawL.y, 0.15f, swipe);
        targetPose.frontPawL.z += 0.15f * swipe;
      } else if (hopAir > 0.02f) {
        targetPose.frontPawL.y += 0.04f * hopAir;
        targetPose.frontPawL.z += 0.03f * hopAir;
      }
      if (swipe > 0.02f && swipeSide > 0) {
        targetPose.frontPawR.x -= 0.04f * swipe;
        targetPose.frontPawR.y = lerpf(targetPose.frontPawR.y, 0.15f, swipe);
        targetPose.frontPawR.z += 0.15f * swipe;
      } else if (hopAir > 0.02f) {
        targetPose.frontPawR.y += 0.04f * hopAir;
        targetPose.frontPawR.z += 0.03f * hopAir;
      }
      break;
    }
  }

  // Study Buddy: exact port of Electron's createStudyPose(t, clockGlance, pageFlip)
  const bool applyStudyPose =
      studyPropAmount_ > 0.02f &&
      (state_ == HamsterState::Idle || state_ == HamsterState::LookAround || state_ == HamsterState::Sniff) &&
      !isDraggingAny() &&
      feedingPhase_ == FeedingPhase::None &&
      !ballPlay_.isActive() &&
      !kickBall_.isActive();
  float studyGazeX = eyeCtrl.eyeGazeX;
  float studyGazeY = eyeCtrl.eyeGazeY;
  if (applyStudyPose) {
    const float w = studyPropAmount_;
    const float glance = clampf(studyClockGlance_, 0.0f, 1.0f);
    const float flipSin = (studyPageFlip_ > 0.0f && studyPageFlip_ < 1.0f)
        ? std::sin(studyPageFlip_ * kPi)
        : 0.0f;
    const float lineScan = std::sin(t * 1.15f);
    const float nod = std::sin(t * 2.4f) * 0.014f;
    const float readYaw = lineScan * 0.095f;
    const float readPitch = -0.175f + nod;
    const float clockYaw = -0.36f;
    const float clockPitch = -0.05f;

    HamsterPose sp = createUprightPose();
    sp.squash = 0.014f + 0.005f * std::sin(t * 2.2f);
    sp.headYaw = lerpf(readYaw, clockYaw, glance);
    sp.headPitch = lerpf(readPitch, clockPitch, glance);
    sp.headRoll = lerpf(lineScan * 0.04f, -0.07f, glance);
    sp.neckYaw = lerpf(readYaw * 0.35f, -0.11f, glance);
    sp.neckPitch = lerpf(-0.04f, 0.0f, glance);
    sp.torsoPitch = lerpf(0.055f, 0.01f, glance);
    sp.earTwitchL = 0.04f * std::sin(t * 2.7f) + glance * 0.07f;
    sp.earTwitchR = 0.04f * std::cos(t * 2.3f);
    sp.frontElbowL = {-0.146f, 0.312f, 0.168f};
    sp.frontElbowR = {0.146f, 0.312f + flipSin * 0.025f, 0.168f};
    sp.frontPawL = {-0.088f, 0.256f, 0.232f};
    sp.frontPawR = {0.088f - flipSin * 0.042f, 0.256f + flipSin * 0.055f, 0.232f + flipSin * 0.015f};
    sp.frontPawInward = 0.18f;

    targetPose = lerpPoseAccurate(targetPose, sp, w);
    studyGazeX = lerpf(eyeCtrl.eyeGazeX, lerpf(lineScan * 0.08f, -0.19f, glance), w);
    studyGazeY = lerpf(eyeCtrl.eyeGazeY, lerpf(-0.14f, -0.03f, glance), w);
  }

  const bool kickSkipTurnStep =
      (state_ == HamsterState::KickBall) &&
      (kickBall_.phase == KickBallPhase::PrepareStance ||
       kickBall_.phase == KickBallPhase::KickWindup ||
       kickBall_.phase == KickBallPhase::KickStrike ||
       kickBall_.phase == KickBallPhase::KickFollowThrough);
  if (turnActivity_ > 0.03f && !kickSkipTurnStep) {
    targetPose = applySteppedTurnPose(targetPose, turnStepPhase_, lastTurnDir_, turnActivity_);
  }

  const bool isBlinking = (eyeCtrl.eyeClose > 0.22f);
  targetPose.eyeOpen = (applyStudyPose && !isBlinking) ? lerpf(eyeCtrl.eyeOpen, 0.94f, studyPropAmount_) : eyeCtrl.eyeOpen;
  targetPose.eyeClose = (applyStudyPose && !isBlinking) ? lerpf(eyeCtrl.eyeClose, 0.06f, studyPropAmount_) : eyeCtrl.eyeClose;
  targetPose.eyeGazeX = studyGazeX;
  targetPose.eyeGazeY = studyGazeY;
  targetPose.happyEyes = eyeCtrl.happyEyes;

  float blendSpeed = 9.5f;
  if (state_ == HamsterState::KickBall) {
    blendSpeed = 24.0f;
  } else if (ballPlay_.isActive() && !ballPlay_.isCommittedToEdgeExit()) {
    blendSpeed = 13.0f;
  } else if (state_ == HamsterState::Walk || state_ == HamsterState::Run ||
             state_ == HamsterState::Zoomies || state_ == HamsterState::Hide ||
             state_ == HamsterState::PlayBall) {
    blendSpeed = 20.0f;
  } else if (feedingPhase_ == FeedingPhase::PickingUp ||
             feedingPhase_ == FeedingPhase::Eating ||
             feedingPhase_ == FeedingPhase::Finishing) {
    blendSpeed = 18.0f;
  } else if (state_ == HamsterState::Sleep) {
    blendSpeed = 3.8f;
  } else if (state_ == HamsterState::Pet && hugPhase_ != HugAffectionPhase::None) {
    blendSpeed = (hugPhase_ == HugAffectionPhase::AffectionateWiggle) ? 12.0f : 9.0f;
  } else if (state_ == HamsterState::Pickup || state_ == HamsterState::Drag || state_ == HamsterState::Fall) {
    blendSpeed = 18.0f;
  }

  const HamsterPose prevPose = pose_;
  pose_ = lerpPoseAccurate(prevPose, targetPose, smoothFactor(blendSpeed, dt));

  if (turnActivity_ > 0.03f || state_ == HamsterState::KickBall) {
    const bool samePosture = (std::abs(targetPose.upright - prevPose.upright) < 0.08f);
    const float limbRate = (state_ == HamsterState::KickBall)
        ? 85.0f
        : ((turnActivity_ > 0.75f && samePosture) ? 120.0f : std::max(blendSpeed, 38.0f));
    const float limbT = smoothFactor(limbRate, dt);
    pose_.hindPawL = lerpVec3(prevPose.hindPawL, targetPose.hindPawL, limbT);
    pose_.hindPawR = lerpVec3(prevPose.hindPawR, targetPose.hindPawR, limbT);
    if (targetPose.upright < 0.55f) {
      pose_.frontPawL = lerpVec3(prevPose.frontPawL, targetPose.frontPawL, limbT);
      pose_.frontPawR = lerpVec3(prevPose.frontPawR, targetPose.frontPawR, limbT);
      pose_.frontElbowL = lerpVec3(prevPose.frontElbowL, targetPose.frontElbowL, limbT);
      pose_.frontElbowR = lerpVec3(prevPose.frontElbowR, targetPose.frontElbowR, limbT);
      pose_.frontShoulderL = lerpVec3(prevPose.frontShoulderL, targetPose.frontShoulderL, limbT);
      pose_.frontShoulderR = lerpVec3(prevPose.frontShoulderR, targetPose.frontShoulderR, limbT);
    }
  }

  // Stationary front-facing quadruped loaf polish
  const bool isLocomoting =
      (state_ == HamsterState::Walk || state_ == HamsterState::Run ||
       state_ == HamsterState::Zoomies || state_ == HamsterState::Hide ||
       state_ == HamsterState::PlayBall || state_ == HamsterState::KickBall);
  if (!isLocomoting && pose_.upright < 0.5f && pose_.dangle < 0.5f) {
    const float quadWeight = (1.0f - pose_.upright) * (1.0f - pose_.dangle);
    const float frontFacing = clampf((std::cos(yaw_) - 0.15f) / 0.65f, 0.0f, 1.0f);
    const float quadFront = quadWeight * frontFacing * (1.0f - pose_.sleepCurl);
    if (quadFront > 0.001f) {
      pose_.rumpPos = lerpVec3(pose_.rumpPos, {0.0f, 0.184f, -0.140f}, quadFront);
      pose_.rumpRadius = lerpVec3(pose_.rumpRadius, {0.268f, 0.174f, 0.235f}, quadFront);
      pose_.midPos = lerpVec3(pose_.midPos, {0.0f, 0.194f, 0.010f}, quadFront);
      pose_.midRadius = lerpVec3(pose_.midRadius, {0.250f, 0.176f, 0.220f}, quadFront);
      pose_.chestPos = lerpVec3(pose_.chestPos, {0.0f, 0.178f, 0.140f}, quadFront);
      pose_.chestRadius = lerpVec3(pose_.chestRadius, {0.212f, 0.150f, 0.180f}, quadFront);
      pose_.bellyPos = lerpVec3(pose_.bellyPos, {0.0f, 0.116f, 0.0f}, quadFront);
      pose_.bellyRadius = lerpVec3(pose_.bellyRadius, {0.245f, 0.090f, 0.260f}, quadFront);
      pose_.headPos = lerpVec3(pose_.headPos, {0.0f, 0.204f, 0.216f}, quadFront);
    }
  }

  // Keep blink, gaze, and world-anchored held seed crisp without lag
  pose_.eyeOpen = targetPose.eyeOpen;
  pose_.eyeClose = targetPose.eyeClose;
  pose_.eyeGazeX = targetPose.eyeGazeX;
  pose_.eyeGazeY = targetPose.eyeGazeY;
  pose_.happyEyes = eyeCtrl.happyEyes;
  pose_.heldSeedAmount = targetPose.heldSeedAmount;
  pose_.heldSeedPos = targetPose.heldSeedPos;
  pose_.heldSeedSpin = targetPose.heldSeedSpin;
  pose_.heldSeedTilt = targetPose.heldSeedTilt;
  pose_.seedBite = targetPose.seedBite;
  pose_.mouthOpen = targetPose.mouthOpen;

  if (state_ == HamsterState::Zoomies &&
      hasZoomiesOut_ &&
      zoomiesOut_.phase == ZoomiesPhase::Recovering &&
      zoomiesOut_.recoveryStep == ZoomiesRecoveryStep::Exhale &&
      zoomiesOut_.exhaleProgress >= 0.0f) {
    const float eu = clampf(zoomiesOut_.exhaleProgress, 0.0f, 1.0f);
    pose_.breathPhase = (eu < 0.24f)
        ? lerpf(-kPi * 0.5f, kPi * 0.5f, eu / 0.24f)
        : lerpf(kPi * 0.5f, kPi * 1.5f, (eu - 0.24f) / 0.76f);
  } else {
    pose_.breathPhase = totalTime_ * (state_ == HamsterState::Sleep ? 2.1f : 3.4f);
  }

  pose_.squash = (state_ == HamsterState::Zoomies)
      ? squashVal_
      : clampf(squashVal_ + targetPose.squash, -0.14f, 0.16f);
}

void PonponStateMachine::syncSnapshot() {
  const float es = effScale();

  snapshot_.x = x_;
  snapshot_.y = y_;
  snapshot_.floorY = floorY_;
  snapshot_.scale = scale_;
  snapshot_.dpiScale = dpiScale_;
  snapshot_.yaw = yaw_;
  snapshot_.tilt = tilt_;
  snapshot_.pitch = pitch_;
  snapshot_.visible = visible_;
  snapshot_.pose = pose_;
  snapshot_.house = house_;

  snapshot_.feedingPhase = feedingPhase_;
  const SeedEntity* loose = feeding_.findFirstActiveLooseSeed(feedingPhase_);
  if (loose) {
    snapshot_.hasLooseSeed = true;
    snapshot_.looseSeed = *loose;
    snapshot_.seedInFront = loose->dragging || (std::abs(loose->x - x_) < 130.0f * es);
  } else {
    snapshot_.hasLooseSeed = false;
    snapshot_.looseSeed = SeedEntity{};
    snapshot_.seedInFront = false;
  }

  snapshot_.ball = ball_;
  snapshot_.ballSessionPhase = ballPlay_.phase;
  snapshot_.kickBallPhase = kickBall_.phase;
  snapshot_.ballGlassImpact = kickBall_.glassImpactPulse;
  if (kickBall_.isActive()) {
    snapshot_.ballInFront = ball_.active && ball_.inFront;
  } else {
    snapshot_.ballInFront =
        ball_.active &&
        (ball_.dragging || std::abs(ball_.x - x_) < (ball_.radiusPx + 66.0f) * es);
  }

  snapshot_.particleCount = particleCount_;
  for (size_t i = 0; i < particleCount_; ++i) {
    snapshot_.particles[i] = particles_[i];
  }
  snapshot_.sleepNestAmount = sleepNestAmount_;
}

} // namespace ponpon
