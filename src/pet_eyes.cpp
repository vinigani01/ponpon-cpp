#include "pet_eyes.hpp"

#include <algorithm>
#include <cmath>

#include "pet_controllers.hpp"
#include "ponpon_poses.hpp"
#include "ponpon_types.hpp"

namespace ponpon {
namespace {

float nextFloat01(std::mt19937& rng) {
  std::uniform_real_distribution<float> dist(0.0f, 1.0f);
  return dist(rng);
}

} // namespace

void EyeBehaviorController::triggerBlink(BlinkKind kind, std::mt19937& rng) {
  blink_.active = true;
  blink_.kind = kind;
  blink_.elapsed = 0.0f;
  blink_.pendingDouble = false;
  blink_.doubleGap = 0.0f;

  switch (kind) {
    case BlinkKind::SlowSleepy:
      blink_.closeDur = 0.17f;
      blink_.holdDur = 0.14f;
      blink_.openDur = 0.25f;
      break;
    case BlinkKind::Affectionate:
      blink_.closeDur = 0.14f;
      blink_.holdDur = 0.10f;
      blink_.openDur = 0.20f;
      break;
    case BlinkKind::Startle:
      blink_.closeDur = 0.055f;
      blink_.holdDur = 0.025f;
      blink_.openDur = 0.105f;
      break;
    case BlinkKind::Double:
      blink_.closeDur = 0.06f;
      blink_.holdDur = 0.02f;
      blink_.openDur = 0.095f;
      blink_.pendingDouble = true;
      blink_.doubleGap = 0.09f;
      break;
    case BlinkKind::Normal:
    default:
      blink_.closeDur = 0.06f + nextFloat01(rng) * 0.015f;
      blink_.holdDur = 0.02f + nextFloat01(rng) * 0.015f;
      blink_.openDur = 0.105f + nextFloat01(rng) * 0.025f;
      break;
  }
}

void EyeBehaviorController::triggerStartle() {
  startleTimer_ = 0.28f;
  blink_.active = false;
  blink_.pendingDouble = false;
}

void EyeBehaviorController::resetReorientDwell() {
  offAxisDwellSec_ = 0.0f;
  reorientCooldownSec_ = 2.0f;
}

void EyeBehaviorController::triggerCuriousPerk() {
  earPerkPulse_ = std::max(earPerkPulse_, 0.85f);
}

float EyeBehaviorController::evaluateBlinkClosure(float dt, EmotionMood mood, std::mt19937& rng) {
  if (mood == EmotionMood::Sleeping) {
    blink_.active = false;
    blink_.pendingDouble = false;
    return 0.0f;
  }

  if (startleTimer_ > 0.0f) {
    const float prev = startleTimer_;
    startleTimer_ = std::max(0.0f, startleTimer_ - dt);
    if (prev > 0.12f && startleTimer_ <= 0.12f) {
      triggerBlink(BlinkKind::Startle, rng);
    }
  }

  if (!blink_.active) {
    if (blink_.doubleGap > 0.0f) {
      blink_.doubleGap -= dt;
      if (blink_.doubleGap <= 0.0f) {
        triggerBlink(BlinkKind::Normal, rng);
      }
      return 0.0f;
    }

    blink_.nextTimer -= dt;
    if (blink_.nextTimer <= 0.0f) {
      if (mood == EmotionMood::Sleepy) {
        triggerBlink(BlinkKind::SlowSleepy, rng);
        blink_.nextTimer = 1.6f + nextFloat01(rng) * 1.9f;
      } else if (mood == EmotionMood::Petted || mood == EmotionMood::Affectionate) {
        triggerBlink(BlinkKind::Affectionate, rng);
        blink_.nextTimer = 1.9f + nextFloat01(rng) * 2.2f;
      } else if (mood == EmotionMood::Relaxed) {
        triggerBlink(nextFloat01(rng) < 0.22f ? BlinkKind::Double : BlinkKind::Normal, rng);
        blink_.nextTimer = 3.4f + nextFloat01(rng) * 3.4f;
      } else {
        triggerBlink(nextFloat01(rng) < 0.14f ? BlinkKind::Double : BlinkKind::Normal, rng);
        blink_.nextTimer = 2.6f + nextFloat01(rng) * 3.8f;
      }
    }
    return 0.0f;
  }

  blink_.elapsed += dt;
  const float closeDur = blink_.closeDur;
  const float holdDur = blink_.holdDur;
  const float openDur = blink_.openDur;
  const float total = closeDur + holdDur + openDur;

  if (blink_.elapsed >= total) {
    blink_.active = false;
    if (blink_.pendingDouble) {
      blink_.pendingDouble = false;
      blink_.doubleGap = 0.085f;
    }
    return 0.0f;
  }

  if (blink_.elapsed < closeDur) {
    const float u = blink_.elapsed / std::max(0.001f, closeDur);
    return u * u * (3.0f - 2.0f * u);
  }
  if (blink_.elapsed < closeDur + holdDur) {
    return 1.0f;
  }
  const float u = (blink_.elapsed - closeDur - holdDur) / std::max(0.001f, openDur);
  const float easeOut = 1.0f - std::pow(1.0f - u, 2.2f);
  return 1.0f - easeOut;
}

EyeControlOutput EyeBehaviorController::update(const EyeUpdateInput& input, std::mt19937& rng) {
  const float dt = input.dt;
  const HamsterState state = input.state;
  const float stateTime = input.stateTime;
  const float totalTime = input.totalTime;
  const float unitPx = std::max(24.0f, kBasePetHeightPx * input.petScale);

  reorientCooldownSec_ = std::max(0.0f, reorientCooldownSec_ - dt);
  earPerkPulse_ = std::max(0.0f, earPerkPulse_ - dt * 2.4f);

  // 1. Determine emotional state & eyelid mood
  const float sleepRatio = clampf(
      (input.sleepInactivitySec - kSleepInactivitySec * 0.62f) / (kSleepInactivitySec * 0.38f),
      0.0f,
      1.0f);

  const bool isHugging = (input.hugPhase != HugAffectionPhase::None &&
                          input.hugPhase != HugAffectionPhase::ReturnToIdle);

  const bool isBallPlayAlert =
      state == HamsterState::PlayBall ||
      state == HamsterState::KickBall ||
      input.kickBallPhase != KickBallPhase::Idle ||
      (input.ballActive &&
       (input.ballSessionPhase == BallSessionPhase::BallEntering ||
        input.ballSessionPhase == BallSessionPhase::NoticeBall ||
        input.ballSessionPhase == BallSessionPhase::InspectBall ||
        input.ballSessionPhase == BallSessionPhase::Playing ||
        input.ballSessionPhase == BallSessionPhase::FinalPush ||
        input.ballSessionPhase == BallSessionPhase::BallExiting));

  EmotionMood mood = EmotionMood::Calm;
  if (state == HamsterState::Sleep) {
    mood = EmotionMood::Sleeping;
  } else if (state == HamsterState::Pet && isHugging) {
    mood = EmotionMood::Affectionate;
  } else if (state == HamsterState::Pet) {
    mood = EmotionMood::Petted;
  } else if (state == HamsterState::Flinch || startleTimer_ > 0.0f) {
    mood = EmotionMood::Startled;
  } else if (state == HamsterState::Pickup) {
    mood = (stateTime < 0.28f) ? EmotionMood::Startled : EmotionMood::Curious;
  } else if (state == HamsterState::Drag) {
    mood = EmotionMood::Curious;
  } else if (state == HamsterState::Fall) {
    mood = EmotionMood::Startled;
  } else if (state == HamsterState::Wake) {
    mood = (stateTime < 0.45f) ? EmotionMood::Sleepy : EmotionMood::Calm;
  } else if (input.feedingPhase == FeedingPhase::Finishing ||
             input.feedingPhase == FeedingPhase::Satisfied) {
    mood = EmotionMood::Affectionate;
  } else if (state == HamsterState::Eat || input.hasActiveSeed) {
    mood = EmotionMood::Curious;
  } else if (isBallPlayAlert) {
    mood = EmotionMood::Curious;
  } else if (state == HamsterState::Zoomies) {
    if (input.zoomiesPhase == ZoomiesPhase::Decelerating ||
        input.zoomiesPhase == ZoomiesPhase::Recovering) {
      mood = (input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Steady)
                 ? EmotionMood::Calm
                 : EmotionMood::Relaxed;
    } else {
      mood = EmotionMood::Curious;
    }
  } else if (sleepRatio > 0.12f &&
             (state == HamsterState::Idle || state == HamsterState::Sniff ||
              state == HamsterState::LookAround || state == HamsterState::Groom)) {
    mood = EmotionMood::Sleepy;
  } else if (state == HamsterState::Sniff || state == HamsterState::LookAround ||
             state == HamsterState::Greet ||
             (input.cursorIdleSec < 2.2f && !input.cursorInsidePet)) {
    mood = EmotionMood::Curious;
  } else if (state == HamsterState::Idle && stateTime > 1.8f) {
    mood = EmotionMood::Relaxed;
  }

  // 2. Stabilize cursor target (deadzone + velocity-damped filter)
  float cursorDeltaPx = 0.0f;
  if (!hasStableCursor_) {
    stableCursorX_ = input.cursorX;
    stableCursorY_ = input.cursorY;
    hasStableCursor_ = true;
  } else {
    cursorDeltaPx = std::hypot(input.cursorX - stableCursorX_, input.cursorY - stableCursorY_);
    if (cursorDeltaPx > 4.0f * input.petScale) {
      const float speedNorm = clampf(cursorDeltaPx / (220.0f * input.petScale), 0.0f, 1.0f);
      const float filterRate = lerpf(14.0f, 9.2f, speedNorm);
      const float s = 1.0f - std::exp(-filterRate * dt);
      stableCursorX_ = lerpf(stableCursorX_, input.cursorX, s);
      stableCursorY_ = lerpf(stableCursorY_, input.cursorY, s);
    }
  }

  // 3. Natural non-robotic exploratory offsets
  exploreTimer_ -= dt;
  if (exploreTimer_ <= 0.0f) {
    exploreTimer_ = 1.15f + nextFloat01(rng) * 1.1f;
    exploreX_ = (nextFloat01(rng) - 0.5f) * 0.042f;
    exploreY_ = (nextFloat01(rng) - 0.5f) * 0.030f;
    exploreRoll_ = (nextFloat01(rng) - 0.5f) * 0.055f;
  }

  // 4. Hierarchical targets: Eyes -> Head -> Neck -> Upper Torso -> Optional Body Reorient
  AttentionKind attention = AttentionKind::None;
  float targetGazeX = 0.0f;
  float targetGazeY = 0.0f;
  float targetHeadYaw = 0.0f;
  float targetHeadPitch = 0.0f;
  float targetHeadRoll = 0.0f;
  float targetNeckYaw = 0.0f;
  float targetNeckPitch = 0.0f;
  float targetTorsoYaw = 0.0f;
  float targetTorsoPitch = 0.0f;
  float targetTorsoRoll = 0.0f;
  float rawTargetAzimuth = 0.0f;
  bool hasRequestedBodyTurnYaw = false;
  float requestedBodyTurnYaw = 0.0f;

  auto projectTargetAngles = [&](float sx, float sy, float assumedWorldZ, float& outAz, float& outEl) {
    const float wx = (sx - input.petX) / unitPx;
    const float wy = (input.petY - sy) / unitPx;
    const float wz = assumedWorldZ;

    const float c = std::cos(input.petYaw);
    const float s = std::sin(input.petYaw);
    const float lx = wx * c - wz * s;
    const float lz = wx * s + wz * c;

    const float relX = lx;
    const float relY = wy - input.headPosY;
    const float relZ = lz - input.headPosZ * 0.4f + 0.24f;

    outAz = std::atan2(relX, relZ);
    outEl = std::atan2(relY, std::max(0.28f, std::hypot(relX, relZ)));
  };

  auto applyHierarchy = [&](float az,
                            float el,
                            float gazeGain,
                            float headGain,
                            float neckGain,
                            float torsoGain,
                            float rollGain,
                            bool allowTorso,
                            bool applyExploratory) {
    rawTargetAzimuth = az;
    const float absAz = std::abs(az);

    const float effectiveAz = (absAz <= 1.25f)
        ? az
        : std::copysign(lerpf(1.25f, 0.72f, clampf((absAz - 1.25f) / 1.65f, 0.0f, 1.0f)), az);
    const float absEff = std::abs(effectiveAz);
    const float signEff = (effectiveAz >= 0.0f) ? 1.0f : -1.0f;

    const float expX = applyExploratory ? exploreX_ : 0.0f;
    const float expY = applyExploratory ? exploreY_ : 0.0f;
    const float expR = applyExploratory ? exploreRoll_ : 0.0f;

    targetGazeX = clampf(effectiveAz * 0.34f * gazeGain + expX, -0.24f, 0.24f);
    targetGazeY = clampf(el * 0.36f * gazeGain + expY, -0.18f, 0.18f);

    const float headExcess = std::max(0.0f, absEff - 0.055f);
    targetHeadYaw = clampf(signEff * headExcess * 0.56f * headGain + expX * 0.45f, -0.44f, 0.44f);
    targetHeadPitch = clampf(el * 0.44f * headGain + expY * 0.4f, -0.22f, 0.24f);
    targetHeadRoll = clampf(targetHeadYaw * 0.16f * rollGain + expR, -0.14f, 0.14f);

    const float neckExcess = std::max(0.0f, absEff - 0.20f);
    targetNeckYaw = clampf(signEff * neckExcess * 0.27f * neckGain, -0.16f, 0.16f);
    const float elNeckSign = (el > 0.0f) ? 1.0f : (el < 0.0f ? -1.0f : 0.0f);
    const float elNeckExcess = elNeckSign * std::max(0.0f, std::abs(el) - 0.08f);
    targetNeckPitch = clampf(elNeckExcess * 0.18f * neckGain, -0.09f, 0.09f);

    if (allowTorso) {
      const float torsoExcess = std::max(0.0f, absEff - 0.52f);
      targetTorsoYaw = clampf(signEff * torsoExcess * 0.36f * torsoGain, -0.22f, 0.22f);
      const float elTorsoExcess = elNeckSign * std::max(0.0f, std::abs(el) - 0.18f);
      targetTorsoPitch = clampf(elTorsoExcess * 0.16f * torsoGain, -0.08f, 0.09f);
      targetTorsoRoll = clampf(targetTorsoYaw * 0.12f, -0.04f, 0.04f);
    }

    if (absAz > 1.32f && offAxisDwellSec_ > 0.55f) {
      attentionStage_ = AttentionStage::OptionalBodyReorient;
    } else if (allowTorso && std::abs(targetTorsoYaw) > 0.025f) {
      attentionStage_ = AttentionStage::NeckAdjust;
    } else if (std::abs(targetNeckYaw) > 0.02f) {
      attentionStage_ = AttentionStage::NeckAdjust;
    } else if (std::abs(targetHeadYaw) > 0.025f || std::abs(targetHeadPitch) > 0.025f) {
      attentionStage_ = AttentionStage::HeadTrack;
    } else {
      attentionStage_ = AttentionStage::EyeTrack;
    }
  };

  auto computeCurrentSeedRel = [&]() -> SeedRelativeResult {
    SeedRelativeInput in{};
    in.petX = input.petX;
    in.petY = input.petY;
    in.petYaw = input.petYaw;
    in.petScale = input.petScale;
    in.headPosY = input.headPosY;
    in.seedX = input.activeSeedX;
    in.seedY = input.activeSeedY;
    in.committedSideMode = seedSideMode_;
    in.committedSpinSide = seedSpinSide_;
    in.turnWasActive = seedTurnActive_;
    return computeSeedTargetRelative(in);
  };

  const float cursorAssumedZ = 0.14f + 0.70f * std::abs(std::cos(input.petYaw));
  const float seedAssumedZ = 0.08f + 0.26f * std::abs(std::cos(input.petYaw));
  const bool isCursorWatchState =
      (state == HamsterState::Idle || state == HamsterState::Sniff ||
       state == HamsterState::LookAround || state == HamsterState::Greet ||
       state == HamsterState::Turn || state == HamsterState::Wake ||
       state == HamsterState::Flinch || state == HamsterState::Land);

  if (state == HamsterState::Sleep) {
    attention = AttentionKind::None;
    attentionStage_ = AttentionStage::Idle;
    targetGazeY = -0.06f;
  } else if (state == HamsterState::Groom) {
    attention = AttentionKind::None;
    attentionStage_ = AttentionStage::ReturnToRelaxedPose;
    targetGazeY = -0.09f;
  } else if (state == HamsterState::Pickup || state == HamsterState::Drag) {
    attention = AttentionKind::Autonomous;
    attentionStage_ = (state == HamsterState::Pickup) ? AttentionStage::NoticeTarget : AttentionStage::EyeTrack;
    const float dragNorm = clampf(input.dragVx / 520.0f, -1.0f, 1.0f);
    targetGazeX = clampf(dragNorm * 0.22f + 0.11f * std::sin(totalTime * 3.1f), -0.26f, 0.26f);
    const float pickupLift = (state == HamsterState::Pickup && stateTime < 0.25f) ? 0.04f : 0.0f;
    targetGazeY = clampf(0.06f + 0.045f * std::sin(totalTime * 2.4f) + pickupLift, -0.14f, 0.18f);
  } else if (state == HamsterState::Fall) {
    attention = AttentionKind::Autonomous;
    attentionStage_ = AttentionStage::EyeTrack;
    targetGazeX = clampf(input.dragVx / 600.0f, -0.22f, 0.22f);
    targetGazeY = -0.15f;
  } else if (input.feedingPhase == FeedingPhase::Finishing) {
    attention = AttentionKind::None;
    attentionStage_ = AttentionStage::ReturnToRelaxedPose;
    targetGazeY = -0.06f;
  } else if (input.feedingPhase == FeedingPhase::Satisfied) {
    attention = AttentionKind::Cursor;
    float az = 0.0f;
    float el = 0.0f;
    projectTargetAngles(stableCursorX_, stableCursorY_, cursorAssumedZ, az, el);
    applyHierarchy(az, el, 0.9f, 0.75f, 0.65f, 0.5f, 0.9f, true, false);
  } else if (state == HamsterState::Eat ||
             input.feedingPhase == FeedingPhase::Holding ||
             input.feedingPhase == FeedingPhase::Eating) {
    attention = AttentionKind::Seed;
    if (input.feedingPhase == FeedingPhase::PickingUp && input.hasActiveSeed) {
      const SeedRelativeResult seedRel = computeCurrentSeedRel();
      seedSideMode_ = seedRel.sideMode;
      seedSpinSide_ = seedRel.spinSide;
      applyHierarchy(seedRel.bodyAzimuth, seedRel.headElevation, 1.0f, 0.85f, 0.7f, 0.0f, 0.4f, false, false);
    } else if (input.feedingPhase == FeedingPhase::Inspecting && input.hasActiveSeed) {
      const SeedRelativeResult seedRel = computeCurrentSeedRel();
      seedSideMode_ = seedRel.sideMode;
      seedSpinSide_ = seedRel.spinSide;
      applyHierarchy(seedRel.bodyAzimuth, seedRel.headElevation, 1.0f, 0.95f, 0.9f, 0.75f, 0.7f, true, true);
      if (seedRel.needsBodyTurn) {
        attentionStage_ = AttentionStage::OptionalBodyReorient;
      }
    } else {
      const float relax = input.hasActiveSeed ? clampf(input.activeSeedEatenProgress * 0.7f, 0.0f, 0.6f) : 0.0f;
      targetGazeX = 0.0f;
      targetGazeY = lerpf(-0.15f, -0.05f, relax);
      attentionStage_ = AttentionStage::HeadTrack;
    }
  } else if (input.hasActiveSeed) {
    attention = AttentionKind::Seed;
    const SeedRelativeResult seedRel = computeCurrentSeedRel();
    seedSideMode_ = seedRel.sideMode;
    seedSpinSide_ = seedRel.spinSide;

    const bool allowTorso = (state != HamsterState::Walk && state != HamsterState::Run);
    applyHierarchy(seedRel.bodyAzimuth, seedRel.headElevation, 1.05f, 1.0f, 1.0f, 0.95f, 0.85f, allowTorso, false);

    if (input.feedingPhase == FeedingPhase::Noticing &&
        !input.activeSeedDragged &&
        input.feedingPhaseTime < 0.16f) {
      attentionStage_ = AttentionStage::NoticeTarget;
    }

    if (seedRel.needsBodyTurn) {
      offAxisDwellSec_ += dt;
      if (offAxisDwellSec_ >= kSeedTurnDwellSec) {
        seedTurnActive_ = true;
        requestedBodyTurnYaw = seedRel.desiredBodyYaw;
        hasRequestedBodyTurnYaw = true;
        attentionStage_ = AttentionStage::OptionalBodyReorient;
      }
    } else {
      seedTurnActive_ = false;
      offAxisDwellSec_ = std::max(0.0f, offAxisDwellSec_ - dt * 3.0f);
    }
  } else if (state == HamsterState::Zoomies) {
    attention = AttentionKind::Autonomous;
    attentionStage_ = AttentionStage::Idle;
    targetGazeX = (input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Exhale)
                      ? 0.0f
                      : clampf(input.zoomiesHeadYaw * 0.65f, -0.22f, 0.22f);
    targetGazeY = (input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Groom)
                      ? -0.09f
                      : (input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Exhale ? -0.06f : 0.03f);
  } else if (state == HamsterState::KickBall || input.kickBallPhase != KickBallPhase::Idle) {
    attention = AttentionKind::Ball;
    if (prevAttention_ != AttentionKind::Ball ||
        input.kickBallPhase == KickBallPhase::ScreenImpact) {
      earPerkPulse_ = std::max(earPerkPulse_, 1.0f);
    }
    const float ballAssumedZ = clampf(input.ballZ / unitPx + 0.16f, -0.95f, 2.2f);
    float az = 0.0f;
    float el = 0.0f;
    projectTargetAngles(input.ballX, input.ballY - 18.0f * input.petScale, ballAssumedZ, az, el);
    const bool isLocomoting = (state == HamsterState::Walk || state == HamsterState::Run);
    const bool allowTorsoHere = (!isLocomoting && state != HamsterState::KickBall);
    applyHierarchy(az, el, 1.05f, 0.96f, 0.85f, allowTorsoHere ? 0.55f : 0.0f, 0.65f, allowTorsoHere, false);
    if (input.kickBallPhase == KickBallPhase::CornerEnter ||
        (input.kickBallPhase == KickBallPhase::NoticeAndApproach && input.kickBallPhaseTime < 0.25f)) {
      attentionStage_ = AttentionStage::NoticeTarget;
    }
  } else if (state == HamsterState::PlayBall ||
             (input.ballActive &&
              (input.ballSessionPhase == BallSessionPhase::BallEntering ||
               input.ballSessionPhase == BallSessionPhase::NoticeBall ||
               input.ballSessionPhase == BallSessionPhase::InspectBall ||
               input.ballSessionPhase == BallSessionPhase::Playing ||
               input.ballSessionPhase == BallSessionPhase::FinalPush ||
               input.ballSessionPhase == BallSessionPhase::BallExiting))) {
    attention = AttentionKind::Ball;
    if (prevAttention_ != AttentionKind::Ball) {
      earPerkPulse_ = std::max(earPerkPulse_, 0.9f);
    }
    float az = 0.0f;
    float el = 0.0f;
    projectTargetAngles(input.ballX, input.ballY - 18.0f * input.petScale, seedAssumedZ, az, el);
    const bool isLocomoting = (state == HamsterState::Walk || state == HamsterState::Run ||
                               state == HamsterState::PlayBall);
    applyHierarchy(az, el, 1.0f, 0.92f, 0.78f, isLocomoting ? 0.0f : 0.65f, 0.65f, !isLocomoting, false);
    if (input.ballSessionPhase == BallSessionPhase::BallEntering ||
        (input.ballSessionPhase == BallSessionPhase::NoticeBall && input.ballPhaseTime < 0.25f)) {
      attentionStage_ = AttentionStage::NoticeTarget;
    }
  } else if (state == HamsterState::Pet && isHugging) {
    attention = AttentionKind::Cursor;
    if (input.hugPhase == HugAffectionPhase::NoticeAffection && input.hugPhaseTime < 0.08f) {
      earPerkPulse_ = std::max(earPerkPulse_, 0.72f);
    }
    float az = 0.0f;
    float el = 0.0f;
    projectTargetAngles(stableCursorX_, stableCursorY_, cursorAssumedZ, az, el);
    applyHierarchy(az, el, 0.92f, 0.78f, 0.55f, 0.28f, 0.95f, true, false);
    if (input.hugPhase == HugAffectionPhase::NoticeAffection && input.hugPhaseTime < 0.18f) {
      attentionStage_ = AttentionStage::NoticeTarget;
    }
  } else if (state == HamsterState::Pet) {
    attention = AttentionKind::Cursor;
    float az = 0.0f;
    float el = 0.0f;
    projectTargetAngles(stableCursorX_, stableCursorY_, cursorAssumedZ, az, el);
    applyHierarchy(az, el, 0.7f, 0.6f, 0.45f, 0.35f, 1.0f, true, false);
  } else if (isCursorWatchState &&
             input.cursorIdleSec < 5.0f &&
             std::hypot(stableCursorX_ - input.petX,
                        stableCursorY_ - (input.petY - 85.0f * input.petScale)) < 560.0f * input.petScale) {
    attention = AttentionKind::Cursor;
    if (prevAttention_ != AttentionKind::Cursor) {
      cursorNoticeSec_ = 0.0f;
      earPerkPulse_ = 1.0f;
      watchFocusSec_ = 0.0f;
      lookAwayTimer_ = 0.0f;
    }
    cursorNoticeSec_ += dt;

    lookAwayCooldown_ = std::max(0.0f, lookAwayCooldown_ - dt);
    if (cursorDeltaPx > 22.0f * input.petScale) {
      lookAwayTimer_ = 0.0f;
      watchFocusSec_ = 0.0f;
      if (cursorDeltaPx > 90.0f * input.petScale) {
        earPerkPulse_ = std::max(earPerkPulse_, 0.55f);
      }
    } else {
      watchFocusSec_ += dt;
    }

    if (lookAwayTimer_ > 0.0f) {
      lookAwayTimer_ -= dt;
      targetGazeX = lookAwayDirX_;
      targetGazeY = lookAwayDirY_;
      targetHeadYaw = lookAwayDirX_ * 1.1f;
      targetHeadPitch = lookAwayDirY_ * 0.7f;
      targetHeadRoll = lookAwayDirX_ * 0.25f;
      attentionStage_ = AttentionStage::ReturnToRelaxedPose;
    } else {
      if (watchFocusSec_ > 3.2f && lookAwayCooldown_ <= 0.0f && input.cursorIdleSec > 1.1f) {
        lookAwayTimer_ = 0.65f + nextFloat01(rng) * 0.45f;
        lookAwayCooldown_ = 3.2f + nextFloat01(rng) * 2.5f;
        lookAwayDirX_ = (nextFloat01(rng) < 0.5f ? -1.0f : 1.0f) * (0.12f + nextFloat01(rng) * 0.08f);
        lookAwayDirY_ = -0.04f + (nextFloat01(rng) - 0.5f) * 0.06f;
        if (!blink_.active && nextFloat01(rng) < 0.6f) {
          triggerBlink(BlinkKind::Normal, rng);
        }
      }

      float az = 0.0f;
      float el = 0.0f;
      projectTargetAngles(stableCursorX_, stableCursorY_, cursorAssumedZ, az, el);
      applyHierarchy(
          az, el, 1.0f, 1.0f, 1.0f, 0.95f, 1.0f,
          state != HamsterState::Turn,
          true);

      if (cursorNoticeSec_ < 0.18f) {
        attentionStage_ = AttentionStage::NoticeTarget;
      }

      const float absAz = std::abs(rawTargetAzimuth);
      if (state == HamsterState::Idle && reorientCooldownSec_ <= 0.0f && absAz > 1.32f) {
        offAxisDwellSec_ += dt;
        const float dwellNeed = (absAz > 1.65f) ? 0.68f : 1.15f;
        if (offAxisDwellSec_ >= dwellNeed) {
          const float turnDelta = clampf(rawTargetAzimuth * 0.72f, -kPi * 0.58f, kPi * 0.58f);
          requestedBodyTurnYaw = clampf(normalizeAngle(input.petYaw + turnDelta), -kPi * 0.55f, kPi * 0.55f);
          hasRequestedBodyTurnYaw = true;
          attentionStage_ = AttentionStage::OptionalBodyReorient;
        }
      } else if (absAz < 1.05f) {
        offAxisDwellSec_ = std::max(0.0f, offAxisDwellSec_ - dt * 2.5f);
      }
    }
  } else {
    attention = AttentionKind::Autonomous;
    offAxisDwellSec_ = 0.0f;
    attentionStage_ = AttentionStage::Idle;
    ambientTimer_ -= dt;
    if (ambientTimer_ <= 0.0f) {
      ambientTimer_ = 2.0f + nextFloat01(rng) * 3.0f;
      ambientTargetX_ = (nextFloat01(rng) - 0.5f) * 0.24f;
      ambientTargetY_ = (nextFloat01(rng) - 0.5f) * 0.14f;
    }
    if (state == HamsterState::LookAround) {
      targetGazeX = 0.14f * std::sin(stateTime * 2.1f);
      targetGazeY = 0.05f * std::cos(stateTime * 1.7f);
    } else if (mood == EmotionMood::Relaxed) {
      targetGazeX = ambientTargetX_ * 0.45f;
      targetGazeY = -0.03f;
    } else {
      targetGazeX = ambientTargetX_;
      targetGazeY = ambientTargetY_;
    }
  }

  if (attention != AttentionKind::Cursor) {
    cursorNoticeSec_ = 0.0f;
    watchFocusSec_ = 0.0f;
    lookAwayTimer_ = 0.0f;
    if (attention != AttentionKind::Seed) {
      offAxisDwellSec_ = std::max(0.0f, offAxisDwellSec_ - dt * 3.0f);
    }
  }
  prevAttention_ = attention;

  // 5. Compute eyelid openness from emotion + blink curve
  float baseOpen = 1.0f;
  float baseHappy = 0.0f;

  switch (mood) {
    case EmotionMood::Sleeping:
      baseOpen = 0.0f;
      baseHappy = 0.18f;
      break;
    case EmotionMood::Petted:
      baseOpen = 0.16f + 0.08f * std::sin(totalTime * 2.2f);
      baseHappy = 0.45f;
      break;
    case EmotionMood::Affectionate:
      if (input.hugPhase == HugAffectionPhase::NoticeAffection) {
        baseOpen = 0.96f;
        baseHappy = 0.20f;
      } else if (input.hugPhase == HugAffectionPhase::RaiseForepaws) {
        baseOpen = 0.91f;
        baseHappy = 0.26f;
      } else if (input.hugPhase == HugAffectionPhase::OpenHugPose) {
        baseOpen = 0.86f;
        baseHappy = 0.30f;
      } else if (input.hugPhase == HugAffectionPhase::HoldPose) {
        baseOpen = 0.82f;
        baseHappy = 0.28f;
      } else if (input.hugPhase == HugAffectionPhase::LowerForepaws) {
        baseOpen = 0.88f;
        baseHappy = 0.18f;
      } else if (input.hugActiveRubbing) {
        baseOpen = 0.62f + 0.05f * std::sin(totalTime * 2.1f);
        baseHappy = 0.36f;
      } else {
        baseOpen = 0.76f + 0.04f * std::sin(totalTime * 2.4f);
        baseHappy = 0.30f;
      }
      break;
    case EmotionMood::Startled:
      baseOpen = (startleTimer_ > 0.12f) ? 1.07f : 1.01f;
      baseHappy = 0.0f;
      break;
    case EmotionMood::Sleepy:
      baseOpen = lerpf(0.86f, 0.40f, sleepRatio) + 0.08f * std::max(0.0f, std::sin(totalTime * 1.3f));
      baseHappy = 0.05f;
      break;
    case EmotionMood::Curious:
      baseOpen = 1.03f;
      baseHappy = 0.0f;
      break;
    case EmotionMood::Relaxed:
      baseOpen = 0.90f;
      baseHappy = 0.05f;
      break;
    case EmotionMood::Calm:
    default:
      baseOpen = 0.98f;
      baseHappy = 0.0f;
      break;
  }

  if (state == HamsterState::Groom ||
      (state == HamsterState::Zoomies && input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Groom)) {
    baseOpen = 0.08f;
    baseHappy = 0.25f;
  } else if (input.feedingPhase == FeedingPhase::Finishing) {
    baseOpen = 0.28f;
    baseHappy = 0.34f;
  } else if (input.feedingPhase == FeedingPhase::Satisfied) {
    baseOpen = (input.feedingPhaseTime < 0.35f) ? 0.38f : 0.88f;
    baseHappy = (input.feedingPhaseTime < 0.35f) ? 0.40f : 0.22f;
  } else if (input.feedingPhase == FeedingPhase::Eating) {
    baseOpen = 0.90f;
    baseHappy = 0.14f;
  } else if (state == HamsterState::Zoomies &&
             input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Exhale) {
    baseOpen = 0.24f;
    baseHappy = 0.40f;
  } else if (state == HamsterState::Pickup) {
    baseOpen = (stateTime < 0.26f) ? 1.07f : 1.03f;
    baseHappy = 0.0f;
  } else if (state == HamsterState::Drag) {
    const float swingAlert = clampf(std::abs(input.dragVx) / 480.0f, 0.0f, 1.0f);
    baseOpen = clampf(1.0f + 0.05f * swingAlert + 0.02f * std::sin(totalTime * 5.2f), 0.96f, 1.07f);
    baseHappy = 0.0f;
  } else if (state == HamsterState::Fall) {
    baseOpen = 1.06f;
    baseHappy = 0.0f;
  } else if (input.kickBallPhase == KickBallPhase::ScreenImpact) {
    baseOpen = 1.07f;
    baseHappy = 0.18f;
  } else if (input.kickBallPhase == KickBallPhase::PetRecover) {
    baseOpen = 0.84f;
    baseHappy = 0.34f;
  }

  const float blinkClosure = evaluateBlinkClosure(dt, mood, rng);
  const float targetOpenness = clampf(baseOpen * (1.0f - blinkClosure), 0.0f, 1.08f);

  // 6. Staged interpolation speeds
  const bool isSeedNoticeFirst =
      (input.feedingPhase == FeedingPhase::Noticing &&
       !input.activeSeedDragged &&
       input.feedingPhaseTime < 0.20f);
  const bool isBallNoticeFirst =
      (attention == AttentionKind::Ball &&
       (input.ballSessionPhase == BallSessionPhase::BallEntering ||
        (input.ballSessionPhase == BallSessionPhase::NoticeBall && input.ballPhaseTime < 0.22f)));
  const bool isCursorNoticeFirst = (attention == AttentionKind::Cursor && cursorNoticeSec_ < 0.18f);
  const bool isNoticingFirst = isSeedNoticeFirst || isBallNoticeFirst || isCursorNoticeFirst;
  const bool isPropAttention = (attention == AttentionKind::Seed || attention == AttentionKind::Ball);

  const float gazeSpeed = isNoticingFirst ? 18.0f : (isPropAttention ? 13.5f : (attention == AttentionKind::Cursor ? 11.5f : 4.8f));
  const float headSpeed = isNoticingFirst ? 2.2f : (isPropAttention ? 7.2f : (attention == AttentionKind::Cursor ? 5.6f : 4.2f));
  const float neckSpeed = isNoticingFirst ? 1.1f : (isPropAttention ? 5.2f : (attention == AttentionKind::Cursor ? 4.0f : 3.2f));
  const float torsoSpeed = isNoticingFirst ? 0.5f : (isPropAttention ? 3.8f : (attention == AttentionKind::Cursor ? 2.7f : 2.4f));

  float lidSpeed = 8.5f;
  if (startleTimer_ > 0.12f) {
    lidSpeed = 78.0f;
  } else if (blink_.active || startleTimer_ > 0.0f) {
    lidSpeed = 36.0f;
  } else if (state == HamsterState::Pickup || state == HamsterState::Drag || state == HamsterState::Fall) {
    lidSpeed = 32.0f;
  } else if (state == HamsterState::Zoomies &&
             input.zoomiesRecoveryStep == ZoomiesRecoveryStep::Exhale) {
    lidSpeed = 6.2f;
  } else if (mood == EmotionMood::Sleeping) {
    lidSpeed = 4.2f;
  }

  gazeX_ = lerpf(gazeX_, targetGazeX, smoothFactor(gazeSpeed, dt));
  gazeY_ = lerpf(gazeY_, targetGazeY, smoothFactor(gazeSpeed, dt));
  headYaw_ = lerpf(headYaw_, targetHeadYaw, smoothFactor(headSpeed, dt));
  headPitch_ = lerpf(headPitch_, targetHeadPitch, smoothFactor(headSpeed, dt));
  headRoll_ = lerpf(headRoll_, targetHeadRoll, smoothFactor(headSpeed * 0.85f, dt));
  neckYaw_ = lerpf(neckYaw_, targetNeckYaw, smoothFactor(neckSpeed, dt));
  neckPitch_ = lerpf(neckPitch_, targetNeckPitch, smoothFactor(neckSpeed, dt));
  torsoYaw_ = lerpf(torsoYaw_, targetTorsoYaw, smoothFactor(torsoSpeed, dt));
  torsoPitch_ = lerpf(torsoPitch_, targetTorsoPitch, smoothFactor(torsoSpeed, dt));
  torsoRoll_ = lerpf(torsoRoll_, targetTorsoRoll, smoothFactor(torsoSpeed, dt));
  eyeOpenness_ = lerpf(eyeOpenness_, targetOpenness, smoothFactor(lidSpeed, dt));

  const float happyRate = (state == HamsterState::Pickup || state == HamsterState::Drag ||
                           state == HamsterState::Fall || mood == EmotionMood::Startled)
                              ? 16.0f
                              : 6.5f;
  happyFactor_ = lerpf(happyFactor_, baseHappy, smoothFactor(happyRate, dt));

  const float earDir = (rawTargetAzimuth >= 0.0f) ? 1.0f : -1.0f;
  const float earReactL = earPerkPulse_ * (earDir < 0.0f ? 0.11f : 0.06f);
  const float earReactR = earPerkPulse_ * (earDir > 0.0f ? 0.11f : 0.06f);

  EyeControlOutput out{};
  out.eyeGazeX = gazeX_;
  out.eyeGazeY = gazeY_;
  out.eyeOpen = eyeOpenness_;
  out.eyeClose = clampf(1.0f - eyeOpenness_, 0.0f, 1.0f);
  out.happyEyes = happyFactor_;
  out.headYawOffset = headYaw_;
  out.headPitchOffset = headPitch_;
  out.headRollOffset = headRoll_;
  out.neckYaw = neckYaw_;
  out.neckPitch = neckPitch_;
  out.torsoYaw = torsoYaw_;
  out.torsoPitch = torsoPitch_;
  out.torsoRoll = torsoRoll_;
  out.earReactL = earReactL;
  out.earReactR = earReactR;
  out.hasRequestedBodyTurnYaw = hasRequestedBodyTurnYaw;
  out.requestedBodyTurnYaw = requestedBodyTurnYaw;
  out.targetAzimuth = rawTargetAzimuth;
  out.attentionStage = attentionStage_;
  out.mood = mood;
  out.attention = attention;
  return out;
}

} // namespace ponpon
