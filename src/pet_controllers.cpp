#include "pet_controllers.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "ponpon_poses.hpp"

namespace ponpon {
namespace {

constexpr float kCamPitch = -0.20f;

float nextFloat01(std::mt19937& rng) {
  std::uniform_real_distribution<float> dist(0.0f, 1.0f);
  return dist(rng);
}

Vec3 rotatePointAroundLocal(
    const Vec3& pt,
    const Vec3& pivot,
    float yaw,
    float pitch,
    float roll) {
  const float x = pt.x - pivot.x;
  const float y = pt.y - pivot.y;
  const float z = pt.z - pivot.z;

  const float cy = std::cos(yaw);
  const float sy = std::sin(yaw);
  const float x1 = cy * x + sy * z;
  const float z1 = -sy * x + cy * z;

  const float cp = std::cos(pitch);
  const float sp = std::sin(pitch);
  const float y2 = cp * y + sp * z1;
  const float z2 = -sp * y + cp * z1;

  const float cr = std::cos(roll);
  const float sr = std::sin(roll);
  const float x3 = cr * x1 + sr * y2;
  const float y3 = -sr * x1 + cr * y2;

  return {pivot.x + x3, pivot.y + y3, pivot.z + z2};
}

struct ViewProj {
  float vx = 0.0f;
  float vy = 0.0f;
  float depth = 0.0f;
};

ViewProj projectLocalToView(const Vec3& localPt, float petYaw) {
  const float c = std::cos(petYaw);
  const float s = std::sin(petYaw);
  const float wx = localPt.x * c + localPt.z * s;
  const float wy = localPt.y;
  const float wz = -localPt.x * s + localPt.z * c;

  const float cosCam = std::cos(kCamPitch);
  const float sinCam = std::sin(kCamPitch);
  return {
      wx,
      0.34f + (wy - 0.34f) * cosCam + wz * sinCam,
      wz * cosCam - (wy - 0.34f) * sinCam,
  };
}

} // namespace

// --- AutonomousScheduler ---

void AutonomousScheduler::reset(float delaySec) {
  nextActionTimer_ = delaySec;
}

void AutonomousScheduler::tick(float dt) {
  nextActionTimer_ = std::max(0.0f, nextActionTimer_ - dt);
  for (float& rem : cooldowns_) {
    if (rem > 0.0f) {
      rem = std::max(0.0f, rem - dt);
    }
  }
}

bool AutonomousScheduler::isReady() const {
  return nextActionTimer_ <= 0.0f;
}

AutonomousDecision AutonomousScheduler::chooseNext(
    float currentX,
    float screenWidth,
    float effScale,
    bool ballActive,
    std::mt19937& rng) {
  struct Candidate {
    HamsterState state;
    float weight;
    float cooldown;
    float minDur;
    float maxDur;
  };
  constexpr Candidate kCandidates[] = {
      {HamsterState::Walk, 32.0f, 2.0f, 2.0f, 4.5f},
      {HamsterState::Sniff, 22.0f, 5.0f, 1.8f, 3.2f},
      {HamsterState::LookAround, 18.0f, 6.0f, 2.2f, 3.8f},
      {HamsterState::Groom, 14.0f, 14.0f, 2.8f, 4.6f},
      {HamsterState::Run, 8.0f, 16.0f, 1.4f, 2.4f},
      {HamsterState::Hide, 7.0f, 26.0f, 4.0f, 7.0f},
  };

  auto allowed = [ballActive](const Candidate&) {
    (void)ballActive;
    return true;
  };

  float availWeight = 0.0f;
  for (const auto& c : kCandidates) {
    if (!allowed(c)) continue;
    const size_t idx = static_cast<size_t>(c.state);
    if (cooldowns_[idx] <= 0.0f && c.state != lastChosen_) {
      availWeight += c.weight;
    }
  }

  const bool useAvailable = (availWeight > 0.0f);
  float totalWeight = availWeight;
  if (!useAvailable) {
    totalWeight = 0.0f;
    for (const auto& c : kCandidates) {
      if (allowed(c)) totalWeight += c.weight;
    }
  }

  float r = nextFloat01(rng) * totalWeight;
  Candidate chosen = kCandidates[0];
  for (const auto& c : kCandidates) {
    if (!allowed(c)) continue;
    if (useAvailable) {
      const size_t idx = static_cast<size_t>(c.state);
      if (cooldowns_[idx] > 0.0f || c.state == lastChosen_) continue;
    }
    r -= c.weight;
    if (r <= 0.0f) {
      chosen = c;
      break;
    }
  }

  lastChosen_ = chosen.state;
  cooldowns_[static_cast<size_t>(chosen.state)] = chosen.cooldown;
  nextActionTimer_ = kAutonomousMinIntervalSec +
                     nextFloat01(rng) * (kAutonomousMaxIntervalSec - kAutonomousMinIntervalSec);

  const float durationSec = chosen.minDur + nextFloat01(rng) * (chosen.maxDur - chosen.minDur);

  AutonomousDecision out{};
  out.state = chosen.state;
  out.durationSec = durationSec;

  if (chosen.state == HamsterState::Walk || chosen.state == HamsterState::Run) {
    const float margin = kEdgePaddingPx * effScale;
    const float minX = margin;
    const float maxX = std::max(margin + 40.0f * effScale, screenWidth - margin);
    float targetX = minX + nextFloat01(rng) * (maxX - minX);
    if (std::abs(targetX - currentX) < 90.0f * effScale) {
      const float mid = (minX + maxX) * 0.5f;
      targetX = (currentX < mid)
          ? std::min(maxX, currentX + 180.0f * effScale)
          : std::max(minX, currentX - 180.0f * effScale);
    }
    out.hasTargetX = true;
    out.targetX = targetX;
  } else if (chosen.state == HamsterState::Hide) {
    out.hideRight = (currentX >= screenWidth * 0.5f);
  }
  return out;
}

// --- SleepController ---

void SleepController::resetInactivity() {
  inactivitySec = 0.0f;
}

bool SleepController::tickAwake(float dt, bool canAutoSleep) {
  if (!canAutoSleep) return false;
  inactivitySec += dt;
  return inactivitySec >= kSleepInactivitySec;
}

void SleepController::enterSleep(bool manual) {
  manualSleep = manual;
  sleepDurationSec = 0.0f;
  zSpawnTimer_ = 0.85f;
  zCount_ = 0;
  breathTimer_ = 2.4f;
  digBurstsDone_ = 0;
  shavingsSpawned_ = false;
}

SleepTickResult SleepController::tickSleeping(float dt) {
  sleepDurationSec += dt;
  zSpawnTimer_ -= dt;
  breathTimer_ -= dt;

  SleepTickResult res{};
  if (!shavingsSpawned_ && sleepDurationSec > 0.22f) {
    shavingsSpawned_ = true;
    res.spawnShavings = true;
  }
  if (digBurstsDone_ == 0 && sleepDurationSec > 0.14f) {
    digBurstsDone_ = 1;
    res.spawnDigBurst = true;
  } else if (digBurstsDone_ == 1 && sleepDurationSec > 0.36f) {
    digBurstsDone_ = 2;
    res.spawnDigBurst = true;
  }
  if (zSpawnTimer_ <= 0.0f) {
    zSpawnTimer_ = 1.55f;
    res.spawnZ = true;
    res.zAlt = (zCount_ % 2 == 1);
    ++zCount_;
  }
  if (breathTimer_ <= 0.0f) {
    breathTimer_ = 2.9f;
    res.spawnBreath = true;
  }
  return res;
}

void SleepController::exitSleep() {
  manualSleep = false;
  inactivitySec = 0.0f;
  sleepDurationSec = 0.0f;
}

// --- ZoomiesController ---

float ZoomiesController::getMargin(float width, float effScale) const {
  return clampf(
      std::max(kEdgePaddingPx * effScale, 78.0f * effScale),
      48.0f,
      std::max(60.0f, width * 0.22f));
}

float ZoomiesController::pickTargetInDirection(
    int dir,
    float width,
    float effScale,
    std::mt19937& rng) const {
  const float margin = getMargin(width, effScale);
  const float minX = margin;
  const float maxX = std::max(margin + 60.0f * effScale, width - margin);
  const float span = maxX - minX;
  const float minDash = std::min(span * 0.62f, 360.0f * effScale);

  if (dir > 0) {
    const float lo = clampf(x_ + minDash, minX + span * 0.55f, maxX);
    const float hi = maxX;
    return lo + nextFloat01(rng) * std::max(10.0f, hi - lo);
  }
  const float lo = minX;
  const float hi = clampf(x_ - minDash, minX, maxX - span * 0.55f);
  return lo + nextFloat01(rng) * std::max(10.0f, hi - lo);
}

void ZoomiesController::enterPhase(ZoomiesPhase next, float duration) {
  phase = next;
  phaseTime = 0.0f;
  phaseDuration = duration;
}

void ZoomiesController::beginTurn(
    int nextDir,
    TurnMode mode,
    float width,
    float effScale,
    std::mt19937& rng) {
  desiredDir_ = nextDir;
  turnMode_ = mode;
  turnStartYaw_ = normalizeAngle(yaw_);
  turnTargetYaw_ = (nextDir > 0) ? (kPi * 0.45f) : (-kPi * 0.45f);
  turnDuration_ = (mode == TurnMode::Edge)
      ? (0.34f + nextFloat01(rng) * 0.06f)
      : (0.32f + nextFloat01(rng) * 0.08f);
  targetX_ = pickTargetInDirection(nextDir, width, effScale, rng);
  enterPhase(ZoomiesPhase::Turning, turnDuration_);
}

void ZoomiesController::start(
    float x,
    float yaw,
    float width,
    float effScale,
    std::mt19937& rng) {
  active = true;
  phase = ZoomiesPhase::Excited;
  phaseTime = 0.0f;
  phaseDuration = 0.32f + nextFloat01(rng) * 0.10f;
  totalTime = 0.0f;
  totalDuration = 7.5f + nextFloat01(rng) * 5.0f;

  x_ = x;
  vx_ = 0.0f;
  yaw_ = normalizeAngle(yaw);

  const float margin = getMargin(width, effScale);
  const float midX = width * 0.5f;
  if (x < midX - 40.0f * effScale) {
    dir_ = 1;
  } else if (x > midX + 40.0f * effScale) {
    dir_ = -1;
  } else {
    const bool nearLeft = x < margin + 70.0f * effScale;
    const bool nearRight = x > width - margin - 70.0f * effScale;
    dir_ = nearLeft ? 1 : (nearRight ? -1 : (nextFloat01(rng) < 0.5f ? 1 : -1));
  }
  desiredDir_ = dir_;
  targetX_ = pickTargetInDirection(dir_, width, effScale, rng);

  hopCount_ = 0;
  burstCount_ = 0;
  lastEdgeTouched_ = EdgeSide::None;
  turnCooldown_ = 1.1f;
  surgeMult_ = 1.0f;
  exhaleEmitted_ = false;

  tilt_ = 0.0f;
  pitch_ = 0.0f;
  squash_ = 0.0f;
  upright_ = 0.25f;
  headYawLead_ = 0.0f;
  spineFlex_ = 0.0f;
  yOffset_ = 0.0f;
  hopAirFactor_ = 0.0f;
}

void ZoomiesController::stop() {
  active = false;
  phase = ZoomiesPhase::Idle;
  vx_ = 0.0f;
  yOffset_ = 0.0f;
  hopAirFactor_ = 0.0f;
}

ZoomiesStepOutput ZoomiesController::step(
    float dt,
    float width,
    float effScale,
    std::mt19937& rng) {
  const float margin = getMargin(width, effScale);
  const float minBoundX = std::max(36.0f, margin * 0.58f);
  const float maxBoundX = std::max(minBoundX + 40.0f, width - margin * 0.58f);

  totalTime += dt;
  phaseTime += dt;
  if (phase == ZoomiesPhase::Sprinting) {
    turnCooldown_ = std::max(0.0f, turnCooldown_ - dt);
  }

  float exhaleProgress = -1.0f;
  float sniffBob = 0.0f;
  float earPerk = 0.08f;
  float headPitchOffset = 0.0f;
  float eyeAlertness = 1.0f;
  bool emitExhale = false;
  bool emitSparkle = false;
  ZoomiesRecoveryStep recoveryStep = ZoomiesRecoveryStep::Steady;

  auto smooth = [dt](float speed) { return 1.0f - std::exp(-speed * dt); };

  switch (phase) {
    case ZoomiesPhase::Excited: {
      const float u = clampf(phaseTime / std::max(0.1f, phaseDuration), 0.0f, 1.0f);
      vx_ = lerpf(vx_, 0.0f, smooth(14.0f));
      const float desiredYaw = (dir_ > 0) ? (kPi * 0.44f) : (-kPi * 0.44f);
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(desiredYaw - yaw_) * smooth(10.0f));
      upright_ = lerpf(upright_, u < 0.45f ? 0.35f : 0.02f, smooth(12.0f));
      squash_ = lerpf(squash_, u < 0.45f ? 0.04f : 0.09f, smooth(14.0f));
      pitch_ = lerpf(pitch_, u < 0.45f ? -0.04f : 0.07f, smooth(12.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(12.0f));
      headYawLead_ = lerpf(headYawLead_, static_cast<float>(dir_) * 0.12f, smooth(12.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(12.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;
      earPerk = 0.14f;
      headPitchOffset = (u < 0.5f) ? 0.11f : -0.02f;

      if (phaseTime >= phaseDuration) {
        burstCount_ = 1;
        surgeMult_ = 1.02f + nextFloat01(rng) * 0.14f;
        turnCooldown_ = 1.15f;
        enterPhase(ZoomiesPhase::Accelerating, 0.32f + nextFloat01(rng) * 0.10f);
      }
      break;
    }

    case ZoomiesPhase::Accelerating: {
      const float u = clampf(phaseTime / std::max(0.1f, phaseDuration), 0.0f, 1.0f);
      const float ease = u * u * (3.0f - 2.0f * u);
      const float targetSpd = static_cast<float>(dir_) * kZoomiesSpeedPx * effScale * surgeMult_;
      vx_ = lerpf(vx_, targetSpd * (0.42f + 0.58f * ease), smooth(9.5f));

      const float targetYaw = (dir_ > 0) ? (kPi * 0.45f) : (-kPi * 0.45f);
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(targetYaw - yaw_) * smooth(14.0f));
      upright_ = lerpf(upright_, 0.0f, smooth(16.0f));
      squash_ = lerpf(squash_, -0.02f * ease, smooth(12.0f));
      pitch_ = lerpf(pitch_, 0.11f * ease, smooth(10.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(10.0f));
      headYawLead_ = lerpf(headYawLead_, 0.0f, smooth(10.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(10.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;
      earPerk = 0.08f;
      headPitchOffset = 0.04f;

      if (phaseTime >= phaseDuration) {
        turnCooldown_ = 1.10f;
        enterPhase(ZoomiesPhase::Sprinting, 1.25f + nextFloat01(rng) * 0.90f);
      }
      break;
    }

    case ZoomiesPhase::Sprinting: {
      if (totalTime >= totalDuration) {
        enterPhase(ZoomiesPhase::Decelerating, 0.72f + nextFloat01(rng) * 0.22f);
        break;
      }

      const float burstWave = 1.0f + 0.08f * std::sin(phaseTime * 4.8f);
      const float sprintSpd = kZoomiesSpeedPx * effScale * surgeMult_ * burstWave;
      vx_ = lerpf(vx_, static_cast<float>(dir_) * sprintSpd, smooth(10.0f));

      const float targetYaw = (dir_ > 0) ? (kPi * 0.45f) : (-kPi * 0.45f);
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(targetYaw - yaw_) * smooth(15.0f));
      upright_ = lerpf(upright_, 0.0f, smooth(16.0f));
      squash_ = lerpf(squash_, 0.0f, smooth(12.0f));
      pitch_ = lerpf(pitch_, 0.095f, smooth(10.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(10.0f));
      headYawLead_ = lerpf(headYawLead_, 0.0f, smooth(12.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(12.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;
      earPerk = 0.06f;

      const float distToEdge = (dir_ > 0) ? (maxBoundX - x_) : (x_ - minBoundX);
      if (distToEdge < 42.0f * effScale) {
        const EdgeSide hitSide = (dir_ > 0) ? EdgeSide::Right : EdgeSide::Left;
        if (hitSide != lastEdgeTouched_ && burstCount_ >= 2 && nextFloat01(rng) < 0.30f) {
          lastEdgeTouched_ = hitSide;
          enterPhase(ZoomiesPhase::Pausing, 0.42f + nextFloat01(rng) * 0.25f);
        } else {
          lastEdgeTouched_ = hitSide;
          beginTurn(dir_ > 0 ? -1 : 1, TurnMode::Edge, width, effScale, rng);
        }
        break;
      }

      if (hopCount_ < 2 &&
          phaseTime > 0.45f &&
          distToEdge > 180.0f * effScale &&
          totalTime < totalDuration - 1.5f &&
          nextFloat01(rng) < dt * 0.48f) {
        hopCount_ += 1;
        enterPhase(ZoomiesPhase::Hopping, 0.40f);
        break;
      }

      const float distTarget = (targetX_ - x_) * static_cast<float>(dir_);
      if (turnCooldown_ <= 0.0f && (distTarget < 24.0f * effScale || phaseTime >= phaseDuration)) {
        const int nextDir = (dir_ > 0) ? -1 : 1;
        if (burstCount_ >= 2 && nextFloat01(rng) < 0.28f) {
          enterPhase(ZoomiesPhase::Pausing, 0.40f + nextFloat01(rng) * 0.30f);
        } else {
          beginTurn(nextDir, TurnMode::Curve, width, effScale, rng);
        }
      }
      break;
    }

    case ZoomiesPhase::Turning: {
      const float u = clampf(phaseTime / std::max(0.14f, phaseDuration), 0.0f, 1.0f);
      const float smoothU = u * u * (3.0f - 2.0f * u);
      const float apexDip = std::sin(u * kPi);
      const float baseSprint = kZoomiesSpeedPx * effScale * surgeMult_;
      const float turnSpeedMag = (turnMode_ == TurnMode::Edge)
          ? baseSprint * lerpf(0.58f, 0.22f, apexDip)
          : baseSprint * lerpf(0.72f, 0.34f, apexDip);

      const float velBlend = smoothU * 2.0f - 1.0f;
      const float forwardSign = static_cast<float>(dir_) * (1.0f - smoothU) +
                                static_cast<float>(desiredDir_) * smoothU;
      vx_ = lerpf(vx_, forwardSign * turnSpeedMag, smooth(14.0f));
      yaw_ = normalizeAngle(lerpf(turnStartYaw_, turnTargetYaw_, smoothU));

      const float leadWindow = std::sin(u * kPi);
      const float turnSign = (desiredDir_ > dir_) ? 1.0f : -1.0f;
      headYawLead_ = lerpf(headYawLead_, turnSign * 0.32f * leadWindow, smooth(16.0f));
      spineFlex_ = lerpf(spineFlex_, turnSign * 0.72f * leadWindow, smooth(14.0f));
      tilt_ = lerpf(tilt_, -turnSign * 0.16f * leadWindow, smooth(12.0f));
      pitch_ = lerpf(pitch_, 0.055f * (1.0f - 0.5f * apexDip), smooth(10.0f));
      upright_ = lerpf(upright_, 0.0f, smooth(14.0f));
      squash_ = lerpf(squash_, 0.03f * apexDip, smooth(12.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;

      if (velBlend > 0.12f) {
        dir_ = desiredDir_;
      }

      if (phaseTime >= phaseDuration) {
        dir_ = desiredDir_;
        burstCount_ += 1;
        surgeMult_ = 0.98f + nextFloat01(rng) * 0.18f;
        turnCooldown_ = 1.15f;
        if (totalTime >= totalDuration) {
          enterPhase(ZoomiesPhase::Decelerating, 0.7f + nextFloat01(rng) * 0.2f);
        } else {
          enterPhase(ZoomiesPhase::Sprinting, 1.20f + nextFloat01(rng) * 0.90f);
        }
      }
      break;
    }

    case ZoomiesPhase::Hopping: {
      const float dur = std::max(0.32f, phaseDuration);
      const float t = phaseTime;
      constexpr float crouchEnd = 0.085f;
      const float airEnd = dur - 0.095f;
      const float sprintSpd = kZoomiesSpeedPx * effScale * 0.96f;

      vx_ = lerpf(vx_, static_cast<float>(dir_) * sprintSpd, smooth(6.0f));
      const float targetYaw = (dir_ > 0) ? (kPi * 0.45f) : (-kPi * 0.45f);
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(targetYaw - yaw_) * smooth(12.0f));
      upright_ = lerpf(upright_, 0.0f, smooth(14.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(12.0f));
      headYawLead_ = lerpf(headYawLead_, 0.0f, smooth(12.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(12.0f));

      if (t < crouchEnd) {
        const float c = t / crouchEnd;
        yOffset_ = 0.0f;
        hopAirFactor_ = 0.0f;
        squash_ = lerpf(squash_, 0.11f * std::sin(c * kPi * 0.5f), smooth(24.0f));
        pitch_ = lerpf(pitch_, 0.04f, smooth(16.0f));
      } else if (t < airEnd) {
        const float a = (t - crouchEnd) / std::max(0.05f, airEnd - crouchEnd);
        const float arc = std::sin(a * kPi);
        const float maxHopPx = 26.0f * effScale;
        yOffset_ = -maxHopPx * arc;
        hopAirFactor_ = arc;
        squash_ = lerpf(squash_, -0.04f * arc, smooth(18.0f));
        pitch_ = lerpf(-0.10f, 0.12f, a);
      } else {
        const float l = clampf((t - airEnd) / std::max(0.04f, dur - airEnd), 0.0f, 1.0f);
        yOffset_ = 0.0f;
        hopAirFactor_ = 0.0f;
        squash_ = lerpf(squash_, 0.11f * std::sin((1.0f - l) * kPi * 0.7f), smooth(22.0f));
        pitch_ = lerpf(pitch_, 0.06f, smooth(14.0f));
      }

      if (phaseTime >= dur) {
        yOffset_ = 0.0f;
        hopAirFactor_ = 0.0f;
        enterPhase(ZoomiesPhase::Sprinting, 0.85f + nextFloat01(rng) * 0.75f);
      }
      break;
    }

    case ZoomiesPhase::Pausing: {
      const float u = clampf(phaseTime / std::max(0.1f, phaseDuration), 0.0f, 1.0f);
      vx_ = lerpf(vx_, 0.0f, smooth(13.0f));
      const float pauseYaw = static_cast<float>(dir_) * 0.42f;
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(pauseYaw - yaw_) * smooth(10.0f));
      upright_ = lerpf(upright_, 0.62f, smooth(11.0f));
      squash_ = lerpf(squash_, u < 0.25f ? 0.04f : 0.0f, smooth(12.0f));
      pitch_ = lerpf(pitch_, 0.0f, smooth(12.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(12.0f));
      headYawLead_ = lerpf(headYawLead_, 0.18f * std::sin(phaseTime * 11.0f), smooth(14.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(12.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;
      sniffBob = std::sin(phaseTime * 19.0f);
      earPerk = 0.12f + 0.04f * std::sin(phaseTime * 14.0f);
      headPitchOffset = 0.06f + 0.04f * std::sin(phaseTime * 16.0f);

      if (phaseTime >= phaseDuration) {
        if (totalTime >= totalDuration) {
          enterPhase(ZoomiesPhase::Decelerating, 0.55f);
          break;
        }
        const int nextDir = (x_ < width * 0.5f) ? 1 : -1;
        dir_ = nextDir;
        desiredDir_ = nextDir;
        targetX_ = pickTargetInDirection(nextDir, width, effScale, rng);
        surgeMult_ = 1.0f + nextFloat01(rng) * 0.16f;
        burstCount_ += 1;
        turnCooldown_ = 1.15f;
        emitSparkle = true;
        enterPhase(ZoomiesPhase::Accelerating, 0.30f + nextFloat01(rng) * 0.10f);
      }
      break;
    }

    case ZoomiesPhase::Decelerating: {
      const float u = clampf(phaseTime / std::max(0.1f, phaseDuration), 0.0f, 1.0f);
      const float decelCurve = std::pow(1.0f - u, 1.6f);
      const float decelTargetVx = static_cast<float>(dir_) * kWalkSpeedPx * effScale * 1.45f * decelCurve;
      vx_ = lerpf(vx_, decelTargetVx, smooth(7.5f));
      const float endYaw = (u > 0.55f) ? 0.0f : (static_cast<float>(dir_) * kPi * 0.44f);
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(endYaw - yaw_) * smooth(7.5f));
      upright_ = lerpf(upright_, u > 0.65f ? 0.55f : 0.0f, smooth(6.5f));
      pitch_ = lerpf(pitch_, 0.06f * decelCurve, smooth(9.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(10.0f));
      squash_ = lerpf(squash_, 0.0f, smooth(10.0f));
      headYawLead_ = lerpf(headYawLead_, 0.0f, smooth(10.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(10.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;
      eyeAlertness = 0.6f;

      if (phaseTime >= phaseDuration) {
        vx_ = 0.0f;
        exhaleEmitted_ = false;
        enterPhase(ZoomiesPhase::Recovering, 2.15f + nextFloat01(rng) * 0.35f);
      }
      break;
    }

    case ZoomiesPhase::Recovering: {
      const float dur = std::max(1.8f, phaseDuration);
      const float u = clampf(phaseTime / dur, 0.0f, 1.0f);
      vx_ = lerpf(vx_, 0.0f, smooth(14.0f));
      yaw_ = normalizeAngle(yaw_ + normalizeAngle(0.0f - yaw_) * smooth(8.0f));
      upright_ = lerpf(upright_, 1.0f, smooth(9.5f));
      pitch_ = lerpf(pitch_, 0.0f, smooth(10.0f));
      tilt_ = lerpf(tilt_, 0.0f, smooth(10.0f));
      spineFlex_ = lerpf(spineFlex_, 0.0f, smooth(10.0f));
      yOffset_ = 0.0f;
      hopAirFactor_ = 0.0f;

      if (u < 0.20f) {
        recoveryStep = ZoomiesRecoveryStep::Steady;
        squash_ = lerpf(squash_, -0.016f, smooth(9.0f));
        eyeAlertness = 0.45f;
        headPitchOffset = 0.03f;
      } else if (u < 0.62f) {
        recoveryStep = ZoomiesRecoveryStep::Exhale;
        const float eu = clampf((u - 0.20f) / 0.42f, 0.0f, 1.0f);
        exhaleProgress = eu;
        if (eu < 0.24f) {
          const float inhale = std::sin((eu / 0.24f) * kPi * 0.5f);
          squash_ = lerpf(squash_, -0.028f * inhale, smooth(10.0f));
          headPitchOffset = 0.045f * inhale;
          earPerk = 0.06f * inhale;
          eyeAlertness = 0.25f;
        } else {
          const float ex = (eu - 0.24f) / 0.76f;
          const float easeOut = 1.0f - std::pow(1.0f - ex, 2.0f);
          squash_ = lerpf(squash_, 0.046f * std::sin(ex * kPi * 0.88f), smooth(8.0f));
          headPitchOffset = lerpf(0.045f, -0.105f, easeOut);
          earPerk = -0.14f * easeOut;
          headYawLead_ = lerpf(headYawLead_, 0.04f * std::sin(ex * kPi), smooth(7.0f));
          eyeAlertness = 0.05f;
          if (!exhaleEmitted_) {
            exhaleEmitted_ = true;
            emitExhale = true;
          }
        }
      } else if (u < 0.82f) {
        recoveryStep = ZoomiesRecoveryStep::Sniff;
        squash_ = lerpf(squash_, 0.0f, smooth(9.0f));
        sniffBob = std::sin(phaseTime * 13.0f) * 0.55f;
        headYawLead_ = 0.16f * std::sin((phaseTime - dur * 0.62f) * 3.8f);
        eyeAlertness = 0.22f;
      } else {
        recoveryStep = ZoomiesRecoveryStep::Groom;
        squash_ = lerpf(squash_, 0.0f, smooth(9.0f));
        headYawLead_ = 0.0f;
        eyeAlertness = 0.0f;
      }

      if (phaseTime >= dur) {
        active = false;
        phase = ZoomiesPhase::Idle;
        ZoomiesStepOutput done{};
        done.phase = ZoomiesPhase::Idle;
        done.x = x_;
        done.yaw = yaw_;
        done.upright = 1.0f;
        done.recoveryStep = ZoomiesRecoveryStep::Groom;
        done.finished = true;
        return done;
      }
      break;
    }

    case ZoomiesPhase::Idle:
    default:
      break;
  }

  x_ += vx_ * dt;
  if (x_ < minBoundX) {
    x_ = minBoundX;
    if ((phase == ZoomiesPhase::Sprinting ||
         phase == ZoomiesPhase::Accelerating ||
         phase == ZoomiesPhase::Hopping) &&
        dir_ < 0) {
      vx_ = std::max(0.0f, vx_ * 0.2f);
      lastEdgeTouched_ = EdgeSide::Left;
      beginTurn(1, TurnMode::Edge, width, effScale, rng);
    }
  } else if (x_ > maxBoundX) {
    x_ = maxBoundX;
    if ((phase == ZoomiesPhase::Sprinting ||
         phase == ZoomiesPhase::Accelerating ||
         phase == ZoomiesPhase::Hopping) &&
        dir_ > 0) {
      vx_ = std::min(0.0f, vx_ * 0.2f);
      lastEdgeTouched_ = EdgeSide::Right;
      beginTurn(-1, TurnMode::Edge, width, effScale, rng);
    }
  }

  const float speedNorm = clampf(
      std::abs(vx_) / std::max(1.0f, kZoomiesSpeedPx * effScale),
      0.0f,
      1.35f);

  ZoomiesStepOutput out{};
  out.phase = phase;
  out.phaseTime = phaseTime;
  out.x = x_;
  out.yOffset = yOffset_;
  out.vx = vx_;
  out.yaw = yaw_;
  out.tilt = tilt_;
  out.pitch = pitch_;
  out.squash = squash_;
  out.upright = upright_;
  out.headYawLead = headYawLead_;
  out.headPitchOffset = headPitchOffset;
  out.earPerk = earPerk;
  out.sniffBob = sniffBob;
  out.eyeAlertness = eyeAlertness;
  out.hopAirFactor = hopAirFactor_;
  out.spineFlex = spineFlex_;
  out.speedNorm = speedNorm;
  out.recoveryStep = recoveryStep;
  out.exhaleProgress = exhaleProgress;
  out.emitExhale = emitExhale;
  out.emitSparkle = emitSparkle;
  out.finished = false;
  return out;
}

// --- InteractionTracker ---

void InteractionTracker::tick(float dt) {
  heartCooldown_ = std::max(0.0f, heartCooldown_ - dt);
  petMotionAccum_ = std::max(0.0f, petMotionAccum_ - dt * 160.0f);
  timeSinceCursorActivitySec += dt;
  hugCooldownSec_ = std::max(0.0f, hugCooldownSec_ - dt);
  passThroughBlockSec_ = std::max(0.0f, passThroughBlockSec_ - dt);

  chestRubScore_ = std::max(0.0f, chestRubScore_ - dt * 28.0f);
  chestApproachScore_ = std::max(0.0f, chestApproachScore_ - dt * 26.0f);

  if ((lastZone_ == PetRegion::ChestBelly || lastInAnticipationZone_) &&
      passThroughBlockSec_ <= 0.0f &&
      lastSpeedPx_ <= 460.0f) {
    chestZoneDwellSec_ = std::min(1.5f, chestZoneDwellSec_ + dt);
  } else {
    chestZoneDwellSec_ = std::max(0.0f, chestZoneDwellSec_ - dt * 2.4f);
  }

  if (lastNearChestBelly_) {
    chestAwaySec_ = 0.0f;
  } else {
    chestAwaySec_ = std::min(10.0f, chestAwaySec_ + dt);
    if (chestAwaySec_ >= 0.22f) {
      hugLockUntilExit_ = false;
    }
  }
}

void InteractionTracker::startHugCooldown(float seconds) {
  hugCooldownSec_ = std::max(hugCooldownSec_, seconds);
  chestRubScore_ = 0.0f;
  chestApproachScore_ = 0.0f;
  chestZoneDwellSec_ = 0.0f;
}

void InteractionTracker::lockHugUntilExit() {
  if (lastNearChestBelly_) {
    hugLockUntilExit_ = true;
  }
  chestApproachScore_ = 0.0f;
  chestZoneDwellSec_ = 0.0f;
}

void InteractionTracker::resetHugAccumulators() {
  chestRubScore_ = 0.0f;
  chestApproachScore_ = 0.0f;
  chestZoneDwellSec_ = 0.0f;
}

bool InteractionTracker::notifyCursorActive() {
  const bool wasAwayLong = (timeSinceCursorActivitySec >= kGreetAwaySec && !greetedAfterAway);
  timeSinceCursorActivitySec = 0.0f;
  if (wasAwayLong) {
    greetedAfterAway = true;
    return true;
  }
  greetedAfterAway = false;
  return false;
}

void InteractionTracker::registerPetMotion(float x, float y, bool& outIsPetting, bool& outEmitHeart) {
  const float dx = x - lastPetX_;
  const float dy = y - lastPetY_;
  lastPetX_ = x;
  lastPetY_ = y;
  const float dist = std::hypot(dx, dy);
  if (dist > 1.0f && dist < 80.0f) {
    petMotionAccum_ = std::min(240.0f, petMotionAccum_ + dist);
  }
  outIsPetting = (petMotionAccum_ > 26.0f);
  outEmitHeart = false;
  if (outIsPetting && heartCooldown_ <= 0.0f) {
    heartCooldown_ = kPetHeartCooldownSec;
    outEmitHeart = true;
  }
}

PointerZoneEvaluation InteractionTracker::evaluatePointer(
    float px,
    float py,
    bool overPet,
    float petX,
    float petY,
    float petYaw,
    float effScale,
    const HamsterPose& pose,
    float totalTime) {
  const float unitPx = std::max(24.0f, kBasePetHeightPx * effScale);
  const float curX = (px - petX) / unitPx;
  const float curY = (petY - py) / unitPx;

  const float u = pose.upright;
  const Vec3 upperPivot{0.0f, lerpf(0.18f, 0.24f, u), lerpf(-0.04f, 0.0f, u)};
  const float torsoScale = std::max(0.0f, 1.0f - pose.sleepCurl);
  const float tYaw = pose.torsoYaw * torsoScale;
  const float tPitch = pose.torsoPitch * torsoScale;
  const float tRoll = pose.torsoRoll * torsoScale;

  const Vec3 chestCenterLocal = rotatePointAroundLocal(
      {pose.chestPos.x, pose.chestPos.y - 0.015f, pose.chestPos.z + lerpf(0.13f, 0.145f, u)},
      upperPivot, tYaw, tPitch, tRoll);
  const Vec3 bellyCenterLocal{
      pose.bellyPos.x,
      pose.bellyPos.y + lerpf(0.01f, 0.035f, u),
      pose.bellyPos.z + lerpf(0.06f, 0.14f, u)};
  const Vec3 headCenterLocal = rotatePointAroundLocal(
      {pose.headPos.x,
       pose.headPos.y + lerpf(0.02f, 0.055f, pose.sleepCurl),
       pose.headPos.z + lerpf(0.04f, 0.01f, pose.sleepCurl)},
      upperPivot, tYaw, tPitch, tRoll);
  const Vec3 backCenterLocal = rotatePointAroundLocal(
      {pose.midPos.x, pose.midPos.y + lerpf(0.14f, 0.02f, u), pose.midPos.z + lerpf(-0.05f, -0.18f, u)},
      upperPivot, tYaw * 0.42f, tPitch * 0.42f, tRoll * 0.42f);
  const Vec3 sideLeftLocal{
      pose.midPos.x - lerpf(0.22f, 0.24f, u), pose.midPos.y, pose.midPos.z - 0.02f};
  const Vec3 sideRightLocal{
      pose.midPos.x + lerpf(0.22f, 0.24f, u), pose.midPos.y, pose.midPos.z - 0.02f};

  const ViewProj pChest = projectLocalToView(chestCenterLocal, petYaw);
  const ViewProj pBelly = projectLocalToView(bellyCenterLocal, petYaw);
  const ViewProj pHead = projectLocalToView(headCenterLocal, petYaw);
  const ViewProj pBack = projectLocalToView(backCenterLocal, petYaw);
  const ViewProj pSideL = projectLocalToView(sideLeftLocal, petYaw);
  const ViewProj pSideR = projectLocalToView(sideRightLocal, petYaw);

  const float facingFront = std::cos(petYaw);
  const bool chestAccessible = (facingFront > -0.35f && std::max(pChest.depth, pBelly.depth) > -0.05f);
  const bool backAccessible =
      (pBack.depth > -0.02f) || (u < 0.45f && curY > pChest.vy + 0.05f && pBack.depth > -0.15f);

  const float chestDistNorm = std::hypot((curX - pChest.vx) / 0.175f, (curY - pChest.vy) / 0.155f);
  const float bellyDistNorm = std::hypot((curX - pBelly.vx) / 0.195f, (curY - pBelly.vy) / 0.165f);
  const float chestNormDist = std::min(chestDistNorm, bellyDistNorm);

  const float chestCenterProjX = (chestDistNorm <= bellyDistNorm) ? pChest.vx : pBelly.vx;
  const float chestCenterProjY = (chestDistNorm <= bellyDistNorm) ? pChest.vy : pBelly.vy;
  const float chestScreenX = petX + chestCenterProjX * unitPx;
  const float chestScreenY = petY - chestCenterProjY * unitPx;

  struct ZoneCand {
    PetRegion region;
    float normDist;
    float depth;
  };
  std::array<ZoneCand, 6> candidates{};
  size_t candCount = 0;

  candidates[candCount++] = {
      PetRegion::Head,
      std::hypot(
          (curX - pHead.vx) / lerpf(0.21f, 0.16f, pose.sleepCurl),
          (curY - pHead.vy) / lerpf(0.19f, 0.13f, pose.sleepCurl)),
      pHead.depth,
  };
  candidates[candCount++] = {
      PetRegion::Side,
      std::hypot((curX - pSideL.vx) / 0.115f, (curY - pSideL.vy) / 0.18f),
      pSideL.depth,
  };
  candidates[candCount++] = {
      PetRegion::Side,
      std::hypot((curX - pSideR.vx) / 0.115f, (curY - pSideR.vy) / 0.18f),
      pSideR.depth,
  };
  if (backAccessible) {
    candidates[candCount++] = {
        PetRegion::Back,
        std::hypot((curX - pBack.vx) / 0.22f, (curY - pBack.vy) / 0.21f),
        pBack.depth,
    };
  }
  if (chestAccessible) {
    candidates[candCount++] = {PetRegion::ChestBelly, chestDistNorm, pChest.depth};
    candidates[candCount++] = {PetRegion::ChestBelly, bellyDistNorm, pBelly.depth};
  }

  PetRegion bestZone = PetRegion::None;
  float bestScore = std::numeric_limits<float>::infinity();
  float bestNormDist = std::numeric_limits<float>::infinity();

  for (size_t i = 0; i < candCount; ++i) {
    const auto& c = candidates[i];
    if (c.normDist > 1.32f) continue;
    const float score = c.normDist - std::min(0.16f, c.depth) * 0.24f;
    if (score < bestScore) {
      bestScore = score;
      bestZone = c.region;
      bestNormDist = c.normDist;
    }
  }

  const float minTorsoCurY = std::max(0.095f, pBelly.vy - 0.115f);
  const float maxTorsoCurY = pHead.vy - 0.045f;
  const bool withinTorsoHeight = (curY >= minTorsoCurY && curY <= maxTorsoCurY);

  if (bestZone == PetRegion::None && overPet) {
    float minFallback = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < candCount; ++i) {
      const auto& c = candidates[i];
      if (c.region == PetRegion::ChestBelly && !withinTorsoHeight) continue;
      const float s = c.normDist - c.depth * 0.20f;
      if (s < minFallback) {
        minFallback = s;
        bestZone = c.region;
      }
    }
  }

  const PetRegion prevZone = lastZone_;
  lastZone_ = bestZone;

  float stepDist = 0.0f;
  float dx = 0.0f;
  float dy = 0.0f;
  if (hasLastMove_) {
    dx = px - lastMoveX_;
    dy = py - lastMoveY_;
    stepDist = std::hypot(dx, dy);
  }
  const float dtMove = std::min(0.25f, std::max(1.0f / 60.0f, totalTime - lastMoveTimeSec_));
  lastMoveX_ = px;
  lastMoveY_ = py;
  hasLastMove_ = true;
  lastMoveTimeSec_ = totalTime;

  const float speedPx = stepDist / dtMove;
  lastSpeedPx_ = speedPx;

  const bool crossedFastFromBehind =
      (prevZone == PetRegion::Back && bestZone == PetRegion::ChestBelly && speedPx > 480.0f * effScale);
  const bool rapidPassThrough = (stepDist > 26.0f * effScale || speedPx > 720.0f * effScale);
  if (crossedFastFromBehind || rapidPassThrough) {
    passThroughBlockSec_ = std::max(passThroughBlockSec_, 0.32f);
    chestApproachScore_ *= 0.25f;
    chestRubScore_ *= 0.25f;
    chestZoneDwellSec_ = 0.0f;
  }

  bool isChestBellyRubbing = false;
  if (stepDist >= 1.1f * effScale && passThroughBlockSec_ <= 0.0f) {
    const float dirX = dx / stepDist;
    const float dirY = dy / stepDist;
    const float dirDot = dirX * lastMoveDirX_ + dirY * lastMoveDirY_;
    lastMoveDirX_ = dirX;
    lastMoveDirY_ = dirY;

    if (bestZone == PetRegion::ChestBelly && bestNormDist <= 1.25f && speedPx <= 680.0f * effScale) {
      const float reversalBonus = (dirDot < -0.15f) ? 1.6f : 1.0f;
      chestRubScore_ = std::min(80.0f * effScale, chestRubScore_ + stepDist * reversalBonus);
      isChestBellyRubbing = (stepDist < 28.0f * effScale);
    }

    if (chestAccessible &&
        bestZone != PetRegion::Head &&
        bestZone != PetRegion::Back &&
        (!overPet || bestZone != PetRegion::Side) &&
        chestNormDist <= kHugAnticipationExitRadius + 0.45f &&
        speedPx <= 440.0f * effScale) {
      const float toChestX = chestScreenX - px;
      const float toChestY = chestScreenY - py;
      const float toChestLen = std::hypot(toChestX, toChestY);
      if (toChestLen > 4.0f * effScale) {
        const float approachDot = (dx * toChestX + dy * toChestY) / (stepDist * toChestLen);
        if (approachDot > 0.22f) {
          chestApproachScore_ = std::min(60.0f * effScale, chestApproachScore_ + stepDist * approachDot);
        } else if (approachDot < -0.35f) {
          chestApproachScore_ = std::max(0.0f, chestApproachScore_ - stepDist * 0.6f);
        }
      }
    }
  }

  const bool isWithinHugAnticipationZone =
      chestAccessible &&
      withinTorsoHeight &&
      bestZone != PetRegion::Head &&
      bestZone != PetRegion::Back &&
      (!overPet || bestZone != PetRegion::Side) &&
      (bestZone == PetRegion::ChestBelly || chestNormDist <= kHugAnticipationEnterRadius);

  const bool isWithinHugExitZone =
      chestAccessible &&
      curY >= std::max(0.08f, pBelly.vy - 0.135f) &&
      curY <= pHead.vy - 0.025f &&
      bestZone != PetRegion::Head &&
      bestZone != PetRegion::Back &&
      (bestZone == PetRegion::ChestBelly || chestNormDist <= kHugAnticipationExitRadius);

  const bool isNearChestBelly =
      chestAccessible &&
      ((bestZone == PetRegion::ChestBelly && curY >= std::max(0.08f, pBelly.vy - 0.135f)) ||
       isWithinHugExitZone);

  lastNearChestBelly_ = isNearChestBelly;
  lastInAnticipationZone_ = isWithinHugAnticipationZone;
  if (isNearChestBelly) {
    chestAwaySec_ = 0.0f;
  }

  bool isPetting = false;
  bool emitHeart = false;
  if (overPet && stepDist > 0.5f) {
    registerPetMotion(px, py, isPetting, emitHeart);
  }

  const bool approachThresholdReached =
      (chestApproachScore_ >= kHugApproachMinScorePx * effScale &&
       chestZoneDwellSec_ >= kHugApproachDwellSec);
  const bool hoverThresholdReached =
      (chestZoneDwellSec_ >= kHugHoverDwellSec && speedPx <= 420.0f * effScale);
  const bool rubThresholdReached =
      (bestZone == PetRegion::ChestBelly && withinTorsoHeight && chestRubScore_ >= 16.0f * effScale);

  const bool shouldTriggerHug =
      chestAccessible &&
      hugCooldownSec_ <= 0.0f &&
      passThroughBlockSec_ <= 0.0f &&
      (rubThresholdReached ||
       (!hugLockUntilExit_ &&
        isWithinHugAnticipationZone &&
        (approachThresholdReached || hoverThresholdReached)));

  PointerZoneEvaluation out{};
  out.zone = bestZone;
  out.chestScreenX = chestScreenX;
  out.chestScreenY = chestScreenY;
  out.chestNormDist = chestNormDist;
  out.chestAccessible = chestAccessible;
  out.isPetting = isPetting;
  out.emitHeart = emitHeart;
  out.shouldTriggerHug = shouldTriggerHug;
  out.isChestBellyRubbing = isChestBellyRubbing;
  out.isNearChestBelly = isNearChestBelly;
  out.isWithinHugAnticipationZone = isWithinHugAnticipationZone;
  out.isWithinHugExitZone = isWithinHugExitZone;
  return out;
}

InteractionTracker::ClickType InteractionTracker::registerClick(float nowSec) {
  const float cutoff = nowSec - kTripleClickWindowSec;
  size_t kept = 0;
  for (size_t i = 0; i < clickCount_; ++i) {
    if (clickTimestamps_[i] >= cutoff) {
      clickTimestamps_[kept++] = clickTimestamps_[i];
    }
  }
  clickCount_ = kept;

  if (clickCount_ >= kMaxClicks) {
    for (size_t i = 1; i < kMaxClicks; ++i) {
      clickTimestamps_[i - 1] = clickTimestamps_[i];
    }
    clickCount_ = kMaxClicks - 1;
  }
  clickTimestamps_[clickCount_++] = nowSec;

  if (clickCount_ >= 3) {
    clickCount_ = 0;
    return ClickType::Triple;
  }
  return ClickType::Single;
}

void InteractionTracker::resetClicks() {
  clickCount_ = 0;
}

// --- Seed Relative Orientation & FeedingManager ---

SeedRelativeResult computeSeedTargetRelative(const SeedRelativeInput& input) {
  const float unitPx = std::max(24.0f, kBasePetHeightPx * input.petScale);
  const float dxPx = input.seedX - input.petX;
  const float dyPx = input.petY - input.seedY;
  const float distPx = std::abs(dxPx);

  const float wx = dxPx / unitPx;
  const float wy = dyPx / unitPx;
  const float facingViewerZ = std::max(0.0f, std::cos(input.petYaw));
  const float wz = 0.08f + 0.26f * facingViewerZ;

  const float c = std::cos(input.petYaw);
  const float s = std::sin(input.petYaw);
  const float localX = wx * c - wz * s;
  const float localZ = wx * s + wz * c;

  const float bodyAzimuth = std::atan2(localX, localZ);
  const float absAzimuth = std::abs(bodyAzimuth);
  const float headElevation = std::atan2(wy - input.headPosY, std::max(0.28f, std::hypot(localX, localZ)));

  const SeedRelativeSector sector =
      (absAzimuth <= 0.85f) ? SeedRelativeSector::Front
                            : ((absAzimuth <= 1.65f) ? SeedRelativeSector::Side : SeedRelativeSector::Behind);

  const float deadzonePx = kSeedCenterlineDeadzonePx * input.petScale;
  const float enterSidePx = kSeedSideEnterPx * input.petScale;
  const float exitSidePx = kSeedSideExitPx * input.petScale;
  const bool inDeadzone = (distPx <= deadzonePx);

  int sideMode = input.committedSideMode;
  if (sideMode == -1) {
    if (dxPx > enterSidePx) sideMode = 1;
    else if (dxPx > -exitSidePx) sideMode = 0;
  } else if (sideMode == 1) {
    if (dxPx < -enterSidePx) sideMode = -1;
    else if (dxPx < exitSidePx) sideMode = 0;
  } else {
    if (dxPx < -enterSidePx) sideMode = -1;
    else if (dxPx > enterSidePx) sideMode = 1;
  }

  const int prevSpin = (input.committedSpinSide != 0)
                           ? input.committedSpinSide
                           : (std::sin(input.petYaw) >= 0.0f ? 1 : -1);
  const int spinSide = (sideMode != 0)
                           ? sideMode
                           : ((distPx > enterSidePx) ? (dxPx >= 0.0f ? 1 : -1) : prevSpin);

  const float threshold = input.turnWasActive ? kSeedBodyTurnExitRad : kSeedBodyTurnEnterRad;
  const bool needsBodyTurn = (absAzimuth > threshold);

  float desiredBodyYaw = 0.0f;
  if (sideMode == 0) {
    desiredBodyYaw = (std::abs(input.petYaw) > 0.85f * kPi) ? (static_cast<float>(spinSide) * 0.08f) : 0.0f;
  } else {
    const float sideMag = clampf(0.32f + (distPx / (240.0f * input.petScale)) * 0.14f, 0.32f, 0.46f) * kPi;
    desiredBodyYaw = static_cast<float>(sideMode) * sideMag;
  }

  SeedRelativeResult out{};
  out.dxPx = dxPx;
  out.dyPx = dyPx;
  out.distPx = distPx;
  out.wx = wx;
  out.wy = wy;
  out.wz = wz;
  out.localX = localX;
  out.localZ = localZ;
  out.bodyAzimuth = bodyAzimuth;
  out.absAzimuth = absAzimuth;
  out.headElevation = headElevation;
  out.sector = sector;
  out.sideMode = sideMode;
  out.spinSide = spinSide;
  out.inDeadzone = inDeadzone;
  out.needsBodyTurn = needsBodyTurn;
  out.desiredBodyYaw = desiredBodyYaw;
  return out;
}

bool FeedingManager::hasActiveSeed() const {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state != SeedState::Consumed) return true;
  }
  return false;
}

SeedEntity* FeedingManager::spawnSeed(
    float x,
    float y,
    float nowSec,
    float vx,
    float vy,
    std::mt19937& rng) {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state != SeedState::Consumed) {
      return &seeds_[i];
    }
  }
  if (seedCount_ >= kMaxSeeds) {
    for (size_t i = 1; i < kMaxSeeds; ++i) {
      seeds_[i - 1] = seeds_[i];
    }
    seedCount_ = kMaxSeeds - 1;
  }
  SeedEntity& s = seeds_[seedCount_++];
  s = SeedEntity{};
  s.id = nextSeedId_++;
  s.x = x;
  s.y = y;
  s.vx = vx;
  s.vy = vy;
  s.grounded = false;
  s.dragging = false;
  s.rotation = (nextFloat01(rng) - 0.5f) * 0.55f;
  s.scale = 1.0f;
  s.eatenProgress = 0.0f;
  s.state = SeedState::Spawning;
  s.createdAt = nowSec;
  return &s;
}

SeedEntity* FeedingManager::getDraggedSeed() {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].dragging) return &seeds_[i];
  }
  return nullptr;
}

const SeedEntity* FeedingManager::getDraggedSeed() const {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].dragging) return &seeds_[i];
  }
  return nullptr;
}

SeedEntity* FeedingManager::getActiveTargetSeed() {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Targeted || seeds_[i].state == SeedState::Eating) {
      return &seeds_[i];
    }
  }
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Idle ||
        seeds_[i].state == SeedState::Dragged ||
        seeds_[i].state == SeedState::Spawning) {
      return &seeds_[i];
    }
  }
  return nullptr;
}

const SeedEntity* FeedingManager::getActiveTargetSeed() const {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Targeted || seeds_[i].state == SeedState::Eating) {
      return &seeds_[i];
    }
  }
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Idle ||
        seeds_[i].state == SeedState::Dragged ||
        seeds_[i].state == SeedState::Spawning) {
      return &seeds_[i];
    }
  }
  return nullptr;
}

SeedEntity* FeedingManager::getEatingSeed() {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Eating) return &seeds_[i];
  }
  return nullptr;
}

const SeedEntity* FeedingManager::getEatingSeed() const {
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state == SeedState::Eating) return &seeds_[i];
  }
  return nullptr;
}

SeedEntity* FeedingManager::findFirstActiveLooseSeed(FeedingPhase phase) {
  if (isSeedHeldPhase(phase)) return nullptr;
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state != SeedState::Consumed) return &seeds_[i];
  }
  return nullptr;
}

const SeedEntity* FeedingManager::findFirstActiveLooseSeed(FeedingPhase phase) const {
  if (isSeedHeldPhase(phase)) return nullptr;
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state != SeedState::Consumed) return &seeds_[i];
  }
  return nullptr;
}

void FeedingManager::consumeActiveSeedsIfNeeded(
    bool consumeIfMostlyEaten,
    FeedingPhase phase,
    float petX,
    float petY,
    float petYaw,
    float floorY,
    float width,
    float effScale) {
  for (size_t i = 0; i < seedCount_; ++i) {
    SeedEntity& s = seeds_[i];
    if (s.state == SeedState::Consumed) continue;
    if (consumeIfMostlyEaten &&
        (phase == FeedingPhase::Finishing ||
         phase == FeedingPhase::Satisfied ||
         (phase == FeedingPhase::Eating && s.eatenProgress > 0.65f))) {
      s.state = SeedState::Consumed;
    } else if (isSeedHeldPhase(phase)) {
      s.state = SeedState::Idle;
      s.x = clampf(petX + std::sin(petYaw) * 44.0f * effScale, 32.0f * effScale, width - 32.0f * effScale);
      s.y = std::min(floorY, petY - 24.0f * effScale);
      s.grounded = false;
      s.vx = 0.0f;
      s.vy = 0.0f;
    } else {
      s.state = SeedState::Idle;
    }
    break;
  }
}

void FeedingManager::updatePhysics(float dt, float floorY, float screenWidth, float effScale) {
  const float margin = 32.0f * effScale;
  for (size_t i = 0; i < seedCount_; ++i) {
    SeedEntity& seed = seeds_[i];
    if (seed.dragging || seed.state == SeedState::Eating || seed.state == SeedState::Consumed) {
      continue;
    }
    if (!seed.grounded) {
      seed.vy += kGravityPx * effScale * dt;
      seed.x += seed.vx * dt;
      seed.y += seed.vy * dt;
      seed.rotation += (seed.vx / std::max(0.5f, effScale)) * 0.004f * dt;

      if (seed.x < margin) {
        seed.x = margin;
        seed.vx = std::abs(seed.vx) * 0.45f;
      } else if (seed.x > screenWidth - margin) {
        seed.x = screenWidth - margin;
        seed.vx = -std::abs(seed.vx) * 0.45f;
      }

      if (seed.y >= floorY) {
        seed.y = floorY;
        if (std::abs(seed.vy) > 125.0f * effScale) {
          seed.vy = -seed.vy * 0.28f;
          seed.vx *= 0.58f;
        } else {
          seed.vy = 0.0f;
          seed.vx = 0.0f;
          seed.grounded = true;
          if (seed.state == SeedState::Spawning) {
            seed.state = SeedState::Idle;
          }
        }
      }
    }
  }

  size_t kept = 0;
  for (size_t i = 0; i < seedCount_; ++i) {
    if (seeds_[i].state != SeedState::Consumed) {
      seeds_[kept++] = seeds_[i];
    }
  }
  seedCount_ = kept;
}

SeedEntity* FeedingManager::startDraggingSeed(uint32_t seedId) {
  for (size_t i = 0; i < seedCount_; ++i) {
    SeedEntity& seed = seeds_[i];
    if (seed.id == seedId && seed.state != SeedState::Eating && seed.state != SeedState::Consumed) {
      seed.dragging = true;
      seed.grounded = false;
      seed.vx = 0.0f;
      seed.vy = 0.0f;
      seed.state = SeedState::Dragged;
      return &seed;
    }
  }
  return nullptr;
}

void FeedingManager::moveDraggedSeed(float x, float y) {
  SeedEntity* seed = getDraggedSeed();
  if (!seed) return;
  seed->x = x;
  seed->y = y;
}

void FeedingManager::releaseDraggedSeed(float floorY) {
  SeedEntity* seed = getDraggedSeed();
  if (!seed) return;
  seed->dragging = false;
  seed->grounded = (seed->y >= floorY);
  if (seed->grounded) seed->y = floorY;
  seed->state = SeedState::Idle;
}

SeedEntity* FeedingManager::findSeedAt(float x, float y, float effScale) {
  const float hitR = kSeedRadiusPx * effScale * 1.9f;
  for (size_t i = seedCount_; i > 0; --i) {
    SeedEntity& s = seeds_[i - 1];
    if (s.state == SeedState::Eating || s.state == SeedState::Consumed) continue;
    const float dx = x - s.x;
    const float dy = y - (s.y - 10.0f * effScale);
    if (dx * dx + dy * dy <= hitR * hitR) {
      return &s;
    }
  }
  return nullptr;
}

const SeedEntity* FeedingManager::findSeedAt(float x, float y, float effScale) const {
  const float hitR = kSeedRadiusPx * effScale * 1.9f;
  for (size_t i = seedCount_; i > 0; --i) {
    const SeedEntity& s = seeds_[i - 1];
    if (s.state == SeedState::Eating || s.state == SeedState::Consumed) continue;
    const float dx = x - s.x;
    const float dy = y - (s.y - 10.0f * effScale);
    if (dx * dx + dy * dy <= hitR * hitR) {
      return &s;
    }
  }
  return nullptr;
}

void FeedingManager::clearAll() {
  seedCount_ = 0;
}

// --- BallPlayController ---

void BallPlayController::enterPhase(BallSessionPhase next) {
  phase = next;
  phaseTime = 0.0f;
  activePushLock_ = false;
  pushTriggeredInBeat_ = false;
  hopLaunchedInBeat_ = false;
  finalPushSniffTime_ = 0.0f;
  finalPushLungeTime_ = 0.0f;
  ballExitedElapsed_ = -1.0f;
}

void BallPlayController::startBeat(BallPlayBeat beat, float durationSec, std::mt19937& rng) {
  playBeat = beat;
  playBeatTime = 0.0f;
  playBeatDuration = durationSec;
  pushTriggeredInBeat_ = false;
  hopLaunchedInBeat_ = false;
  activePushLock_ = (beat == BallPlayBeat::Nudge || beat == BallPlayBeat::PawPush || beat == BallPlayBeat::Hop);
  lastBeat_ = beat;
  hasLastBeat_ = true;
  if (beat == BallPlayBeat::Circle) {
    circleDir_ = (nextFloat01(rng) < 0.5f) ? -1 : 1;
  }
}

void BallPlayController::chooseNextBeat(
    float distToBall,
    float effScale,
    bool waitingForEnd,
    bool wallBlocked,
    std::mt19937& rng) {
  if (waitingForEnd) {
    startBeat(BallPlayBeat::Observe, 1.3f, rng);
    return;
  }
  if (distToBall > 96.0f * effScale) {
    startBeat(BallPlayBeat::Chase, 2.6f, rng);
    return;
  }
  if (wallBlocked && (!hasLastBeat_ || lastBeat_ != BallPlayBeat::Circle)) {
    startBeat(BallPlayBeat::Circle, 1.05f, rng);
    return;
  }

  struct BeatCand {
    BallPlayBeat beat;
    float weight;
    float minD;
    float maxD;
  };
  constexpr BeatCand kPool[] = {
      {BallPlayBeat::Nudge, 28.0f, 0.64f, 0.78f},
      {BallPlayBeat::PawPush, 26.0f, 0.66f, 0.80f},
      {BallPlayBeat::Circle, 16.0f, 1.05f, 1.45f},
      {BallPlayBeat::Hop, 10.0f, 0.62f, 0.74f},
      {BallPlayBeat::Sniff, 12.0f, 0.75f, 1.05f},
      {BallPlayBeat::Observe, 12.0f, 0.65f, 1.05f},
  };

  float total = 0.0f;
  for (const auto& item : kPool) {
    if (!hasLastBeat_ || item.beat != lastBeat_) total += item.weight;
  }
  float r = nextFloat01(rng) * total;
  BeatCand chosen = kPool[0];
  for (const auto& item : kPool) {
    if (hasLastBeat_ && item.beat == lastBeat_) continue;
    r -= item.weight;
    if (r <= 0.0f) {
      chosen = item;
      break;
    }
  }
  const float dur = chosen.minD + nextFloat01(rng) * (chosen.maxD - chosen.minD);
  startBeat(chosen.beat, dur, rng);
}

bool BallPlayController::startSession(
    float petX,
    float width,
    float floorY,
    float effScale,
    BallEntity& ball,
    std::mt19937& rng) {
  if (phase != BallSessionPhase::Idle) return false;

  const float r = ball.radiusPx * effScale;
  entryRight = (petX < width * 0.48f);
  const float enterDir = entryRight ? -1.0f : 1.0f;
  const float startX = entryRight ? (width + r + 24.0f * effScale) : (-r - 24.0f * effScale);
  const float stopX = clampf(
      petX - enterDir * (98.0f + nextFloat01(rng) * 44.0f) * effScale,
      115.0f * effScale,
      width - 115.0f * effScale);
  const float travelDist = std::abs(stopX - startX);

  ball = BallEntity{};
  ball.active = true;
  ball.dragging = false;
  ball.x = startX;
  ball.y = floorY - 14.0f * effScale;
  ball.vx = enterDir * travelDist * 1.65f;
  ball.vy = -95.0f * effScale;
  ball.inFront = true;

  phase = BallSessionPhase::BallEntering;
  phaseTime = 0.0f;
  sessionElapsedSec = 0.0f;
  sessionTargetSec = 17.5f + nextFloat01(rng) * 2.0f;
  ballIdleSec = 0.0f;
  userIdleSec = 10.0f;
  activePushLock_ = false;
  pushTriggeredInBeat_ = false;
  hopLaunchedInBeat_ = false;
  hopYOffset_ = 0.0f;
  hopVy_ = 0.0f;
  hasLastBeat_ = false;
  finalPushSniffTime_ = 0.0f;
  finalPushLungeTime_ = 0.0f;
  ballExitedElapsed_ = -1.0f;
  returnStep_ = ReturnStep::Walk;
  returnRelaxDoneHeart_ = false;
  return true;
}

void BallPlayController::notifyUserInteraction(bool /*isDragging*/, const BallEntity& ball) {
  userIdleSec = 0.0f;
  ballIdleSec = 0.0f;
  if (phase == BallSessionPhase::FinalPush || (phase == BallSessionPhase::BallExiting && ball.active)) {
    enterPhase(BallSessionPhase::Playing);
    playBeat = BallPlayBeat::Observe;
    playBeatTime = 0.0f;
    playBeatDuration = 0.45f;
    pushTriggeredInBeat_ = false;
    hopLaunchedInBeat_ = false;
    activePushLock_ = false;
    lastBeat_ = BallPlayBeat::Observe;
    hasLastBeat_ = true;
  }
}

void BallPlayController::cancelCleanly() {
  phase = BallSessionPhase::Idle;
  phaseTime = 0.0f;
  activePushLock_ = false;
  pushTriggeredInBeat_ = false;
  hopLaunchedInBeat_ = false;
  hopYOffset_ = 0.0f;
  hopVy_ = 0.0f;
  finalPushSniffTime_ = 0.0f;
  finalPushLungeTime_ = 0.0f;
  ballExitedElapsed_ = -1.0f;
}

BallPlayOutput BallPlayController::step(
    float dt,
    float petX,
    float width,
    float effScale,
    BallEntity& ball,
    bool suspendedByUser,
    std::mt19937& rng) {
  BallPlayOutput out{};
  out.phase = phase;
  out.pawSwipeSide = pawSwipeSide_;

  if (phase == BallSessionPhase::Idle) {
    return out;
  }

  const float r = ball.radiusPx * effScale;
  phaseTime += dt;
  sessionElapsedSec += dt;

  if (ball.dragging) {
    userIdleSec = 0.0f;
    ballIdleSec = 0.0f;
  } else {
    userIdleSec += dt;
    ballIdleSec += dt;
  }

  if (suspendedByUser && !isCommittedToEdgeExit()) {
    activePushLock_ = false;
    hopYOffset_ = 0.0f;
    hopVy_ = 0.0f;
    out.phase = phase;
    return out;
  }

  if (hopYOffset_ < 0.0f || hopVy_ < 0.0f) {
    hopVy_ += 1080.0f * effScale * dt;
    hopYOffset_ += hopVy_ * dt;
    if (hopYOffset_ >= 0.0f) {
      hopYOffset_ = 0.0f;
      hopVy_ = 0.0f;
    }
  }
  out.ballHopOffsetY = hopYOffset_;

  const float dxBall = ball.x - petX;
  const float distBall = std::abs(dxBall);
  const int dirToBall = (dxBall >= 0.0f) ? 1 : -1;
  const bool nearLeftWall = (ball.x < 125.0f * effScale && dirToBall < 0);
  const bool nearRightWall = (ball.x > width - 125.0f * effScale && dirToBall > 0);
  const bool wallBlocked = nearLeftWall || nearRightWall;

  switch (phase) {
    case BallSessionPhase::BallEntering: {
      out.desiredPetState = HamsterState::Idle;
      const bool insideBounds = (ball.x > r + 24.0f * effScale && ball.x < width - r - 24.0f * effScale);
      if (insideBounds || phaseTime > 1.4f) {
        enterPhase(BallSessionPhase::NoticeBall);
      }
      break;
    }

    case BallSessionPhase::NoticeBall: {
      out.desiredPetState = HamsterState::Idle;
      const bool ballSettled = (std::abs(ball.vx) < 28.0f * effScale && std::abs(ball.vy) < 25.0f * effScale);
      if ((ballSettled && phaseTime >= 0.65f) || phaseTime >= 1.65f) {
        enterPhase(BallSessionPhase::InspectBall);
      }
      break;
    }

    case BallSessionPhase::InspectBall: {
      if (distBall > 90.0f * effScale) {
        out.desiredPetState = HamsterState::Walk;
        out.hasMoveTargetX = true;
        out.moveTargetX = clampf(ball.x - static_cast<float>(dirToBall) * 82.0f * effScale, 32.0f * effScale, width - 32.0f * effScale);
        out.moveSpeedPx = kWalkSpeedPx * 1.12f * effScale;
        out.hasTargetYaw = true;
        out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.5f;
        out.quadrupedPlayBias = 1.0f;
      } else {
        out.desiredPetState = HamsterState::Sniff;
        out.quadrupedPlayBias = 1.0f;
        out.sniffBoost = 0.85f;
        out.hasTargetYaw = true;
        out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.40f;
        if (phaseTime >= 0.85f) {
          enterPhase(BallSessionPhase::Playing);
          ballIdleSec = 0.0f;
          chooseNextBeat(distBall, effScale, false, wallBlocked, rng);
        }
      }
      break;
    }

    case BallSessionPhase::Playing: {
      if (!ball.active) {
        cancelCleanly();
        out.finishedToIdle = true;
        break;
      }

      if (ball.dragging) {
        out.desiredPetState = HamsterState::Idle;
        out.quadrupedPlayBias = 0.0f;
        activePushLock_ = false;
        startBeat(BallPlayBeat::Observe, 0.45f, rng);
        break;
      }

      const bool userActivelyEngaged = (userIdleSec < 9.5f);
      const bool pastMinSession = (sessionElapsedSec >= sessionTargetSec);
      const bool pauseAutonomousNudge = (!userActivelyEngaged && sessionElapsedSec >= sessionTargetSec - 2.6f);
      const bool inactivityTimedOut = (ballIdleSec >= 10.0f);
      const bool normalSessionReadyToEnd = (pastMinSession && !userActivelyEngaged);

      if (!activePushLock_ && (inactivityTimedOut || normalSessionReadyToEnd)) {
        exitRight = (ball.x >= width * 0.5f);
        enterPhase(BallSessionPhase::FinalPush);
        break;
      }

      playBeatTime += dt;
      out.quadrupedPlayBias = 1.0f;

      if ((playBeat == BallPlayBeat::Observe || playBeat == BallPlayBeat::Sniff) &&
          distBall > 106.0f * effScale &&
          std::abs(ball.vy) < 40.0f * effScale) {
        startBeat(BallPlayBeat::Chase, 2.6f, rng);
      }

      switch (playBeat) {
        case BallPlayBeat::Chase: {
          if (distBall <= 86.0f * effScale) {
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          } else {
            out.desiredPetState = HamsterState::PlayBall;
            out.hasMoveTargetX = true;
            out.moveTargetX = clampf(ball.x - static_cast<float>(dirToBall) * 82.0f * effScale, 28.0f * effScale, width - 28.0f * effScale);
            out.isRunning = (distBall > 185.0f * effScale);
            out.moveSpeedPx = kWalkSpeedPx * (out.isRunning ? 1.48f : 1.18f) * effScale;
            out.hasTargetYaw = true;
            out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.5f;
            if (playBeatTime >= playBeatDuration) {
              chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
            }
          }
          break;
        }

        case BallPlayBeat::Nudge: {
          if (distBall > 104.0f * effScale && !pushTriggeredInBeat_) {
            startBeat(BallPlayBeat::Chase, 2.4f, rng);
            break;
          }
          const float p = clampf(playBeatTime / std::max(0.1f, playBeatDuration), 0.0f, 1.0f);
          out.hasTargetYaw = true;
          out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.40f;

          if (p < 0.34f) {
            const float w = p / 0.34f;
            out.desiredPetState = HamsterState::Idle;
            out.nudgeLean = -0.32f * std::sin(w * kPi * 0.5f);
            out.crouchSquash = 0.045f * std::sin(w * kPi);
          } else if (p < 0.66f) {
            const float s = (p - 0.34f) / 0.32f;
            out.desiredPetState = HamsterState::PlayBall;
            out.nudgeLean = std::sin(s * kPi * 0.65f);
            if (!pushTriggeredInBeat_) {
              out.hasMoveTargetX = true;
              out.moveTargetX = clampf(ball.x - static_cast<float>(dirToBall) * 74.0f * effScale, 26.0f * effScale, width - 26.0f * effScale);
              out.moveSpeedPx = kWalkSpeedPx * 0.72f * effScale;
            }
            if (!pushTriggeredInBeat_ && p >= 0.44f) {
              pushTriggeredInBeat_ = true;
              const int pushDir = nearLeftWall ? 1 : (nearRightWall ? -1 : dirToBall);
              ball.vx = static_cast<float>(pushDir) * (145.0f + nextFloat01(rng) * 65.0f) * effScale;
              ball.vy = -28.0f * effScale;
              ballIdleSec = 0.0f;
              out.emitSparkle = true;
            }
          } else {
            const float f = (p - 0.66f) / 0.34f;
            out.desiredPetState = HamsterState::Idle;
            out.nudgeLean = 0.78f * (1.0f - f);
          }

          if (p >= 1.0f) {
            activePushLock_ = false;
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          }
          break;
        }

        case BallPlayBeat::PawPush: {
          if (distBall > 104.0f * effScale && !pushTriggeredInBeat_) {
            startBeat(BallPlayBeat::Chase, 2.4f, rng);
            break;
          }
          const float p = clampf(playBeatTime / std::max(0.1f, playBeatDuration), 0.0f, 1.0f);
          out.desiredPetState = HamsterState::Idle;
          out.hasTargetYaw = true;
          out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.36f;
          pawSwipeSide_ = (dirToBall > 0) ? -1 : 1;
          out.pawSwipeSide = pawSwipeSide_;
          const float swipeEnv = (p < 0.14f) ? 0.0f : std::sin(clampf((p - 0.14f) / 0.80f, 0.0f, 1.0f) * kPi);
          out.pawSwipeAmount = std::pow(clampf(swipeEnv, 0.0f, 1.0f), 0.85f);
          out.nudgeLean = 0.25f * out.pawSwipeAmount;

          if (!pushTriggeredInBeat_ && p >= 0.48f) {
            pushTriggeredInBeat_ = true;
            const int pushDir = nearLeftWall ? 1 : (nearRightWall ? -1 : dirToBall);
            ball.vx = static_cast<float>(pushDir) * (195.0f + nextFloat01(rng) * 85.0f) * effScale;
            ball.vy = -52.0f * effScale;
            ballIdleSec = 0.0f;
            out.emitSparkle = true;
          }
          if (p >= 1.0f) {
            activePushLock_ = false;
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          }
          break;
        }

        case BallPlayBeat::Circle: {
          const float sideOffset = (88.0f + 14.0f * std::sin(playBeatTime * 2.6f)) * effScale * static_cast<float>(circleDir_);
          const float orbitX = clampf(ball.x + sideOffset, 32.0f * effScale, width - 32.0f * effScale);
          const float dxOrb = orbitX - petX;
          if (std::abs(dxOrb) > 12.0f * effScale) {
            out.desiredPetState = HamsterState::Walk;
            out.hasMoveTargetX = true;
            out.moveTargetX = orbitX;
            out.moveSpeedPx = kWalkSpeedPx * 0.96f * effScale;
            out.hasTargetYaw = true;
            out.targetYaw = (dxOrb >= 0.0f ? 1.0f : -1.0f) * kPi * 0.44f;
          } else {
            out.desiredPetState = HamsterState::Sniff;
            out.sniffBoost = 0.7f;
            out.hasTargetYaw = true;
            out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.38f;
          }
          if (playBeatTime >= playBeatDuration) {
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          }
          break;
        }

        case BallPlayBeat::Hop: {
          const float p = clampf(playBeatTime / std::max(0.1f, playBeatDuration), 0.0f, 1.0f);
          out.desiredPetState = HamsterState::Idle;
          out.hasTargetYaw = true;
          out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.30f;
          if (p < 0.24f) {
            out.crouchSquash = 0.065f * std::sin((p / 0.24f) * kPi * 0.5f);
          } else if (!hopLaunchedInBeat_) {
            hopLaunchedInBeat_ = true;
            hopVy_ = -142.0f * effScale;
            hopYOffset_ = -1.0f * effScale;
          }
          if (p >= 1.0f && hopYOffset_ == 0.0f) {
            activePushLock_ = false;
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          }
          break;
        }

        case BallPlayBeat::Sniff: {
          out.desiredPetState = HamsterState::Sniff;
          out.sniffBoost = 0.85f;
          out.hasTargetYaw = true;
          out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.38f;
          if (playBeatTime >= playBeatDuration) {
            chooseNextBeat(distBall, effScale, pauseAutonomousNudge, wallBlocked, rng);
          }
          break;
        }

        case BallPlayBeat::Observe:
        default: {
          out.desiredPetState = HamsterState::Idle;
          out.hasTargetYaw = true;
          out.targetYaw = static_cast<float>(dirToBall) * kPi * 0.34f;
          if (playBeatTime >= playBeatDuration && !pauseAutonomousNudge) {
            chooseNextBeat(distBall, effScale, false, wallBlocked, rng);
          }
          break;
        }
      }
      break;
    }

    case BallSessionPhase::FinalPush: {
      if (!ball.active) {
        cancelCleanly();
        out.finishedToIdle = true;
        break;
      }
      if (ball.dragging) {
        enterPhase(BallSessionPhase::Playing);
        startBeat(BallPlayBeat::Observe, 0.45f, rng);
        break;
      }

      const float exitDir = exitRight ? 1.0f : -1.0f;
      const float approachX = clampf(ball.x - exitDir * 86.0f * effScale, 28.0f * effScale, width - 28.0f * effScale);
      const float rem = approachX - petX;
      out.quadrupedPlayBias = 1.0f;

      if (std::abs(rem) > 12.0f * effScale && finalPushSniffTime_ == 0.0f) {
        const float walkDir = (rem >= 0.0f) ? 1.0f : -1.0f;
        out.desiredPetState = HamsterState::Walk;
        out.hasMoveTargetX = true;
        out.moveTargetX = approachX;
        out.moveSpeedPx = kWalkSpeedPx * 1.12f * effScale;
        out.hasTargetYaw = true;
        out.targetYaw = walkDir * kPi * 0.5f;
      } else if (finalPushSniffTime_ < 0.38f) {
        finalPushSniffTime_ += dt;
        const float w = clampf(finalPushSniffTime_ / 0.38f, 0.0f, 1.0f);
        out.desiredPetState = HamsterState::Sniff;
        out.sniffBoost = 0.9f;
        out.nudgeLean = -0.30f * w;
        out.crouchSquash = 0.045f * w;
        out.hasTargetYaw = true;
        out.targetYaw = exitDir * kPi * 0.42f;
      } else {
        finalPushLungeTime_ += dt;
        const float lp = clampf(finalPushLungeTime_ / 0.22f, 0.0f, 1.0f);
        out.desiredPetState = HamsterState::PlayBall;
        out.hasTargetYaw = true;
        out.targetYaw = exitDir * kPi * 0.42f;
        out.nudgeLean = std::sin(lp * kPi * 0.5f);
        out.hasMoveTargetX = true;
        out.moveTargetX = clampf(ball.x - exitDir * 72.0f * effScale, 26.0f * effScale, width - 26.0f * effScale);
        out.moveSpeedPx = kWalkSpeedPx * 0.95f * effScale;

        if (lp >= 1.0f) {
          const float distToEdge = exitRight ? (width - ball.x + r + 26.0f * effScale) : (ball.x + r + 26.0f * effScale);
          ball.vx = exitDir * clampf(distToEdge * 1.55f + 220.0f * effScale, 440.0f * effScale, 680.0f * effScale);
          ball.vy = -56.0f * effScale;
          out.emitSparkle = true;
          enterPhase(BallSessionPhase::BallExiting);
        }
      }
      break;
    }

    case BallSessionPhase::BallExiting: {
      const float exitDir = exitRight ? 1.0f : -1.0f;
      out.desiredPetState = HamsterState::Idle;
      out.quadrupedPlayBias = clampf(1.0f - phaseTime * 0.85f, 0.25f, 1.0f);
      out.nudgeLean = std::max(0.0f, 1.0f - phaseTime / 0.25f) * 0.85f;
      out.hasTargetYaw = true;
      out.targetYaw = exitDir * kPi * 0.45f;

      const bool offLeft = (ball.x < -r - 22.0f * effScale);
      const bool offRight = (ball.x > width + r + 22.0f * effScale);
      if (ball.active && (offLeft || offRight)) {
        ball.active = false;
        ball.vx = 0.0f;
        ball.vy = 0.0f;
        ballExitedElapsed_ = 0.0f;
      } else if (!ball.active) {
        ballExitedElapsed_ = std::max(0.0f, ballExitedElapsed_) + dt;
      }

      if ((!ball.active && ballExitedElapsed_ >= 0.25f && phaseTime >= 0.55f) || phaseTime >= 2.8f) {
        ball.active = false;
        enterPhase(BallSessionPhase::ChaseEdge);
      }
      break;
    }

    case BallSessionPhase::ChaseEdge: {
      const float exitDir = exitRight ? 1.0f : -1.0f;
      const float edgeX = exitRight ? (width - kHidePeekOffsetPx * effScale) : (kHidePeekOffsetPx * effScale);
      const float rem = edgeX - petX;
      if (std::abs(rem) > 10.0f * effScale) {
        out.desiredPetState = HamsterState::Run;
        out.hasMoveTargetX = true;
        out.moveTargetX = edgeX;
        out.moveSpeedPx = kRunSpeedPx * 0.85f * effScale;
        out.isRunning = true;
        out.hasTargetYaw = true;
        out.targetYaw = exitDir * kPi * 0.5f;
      } else {
        enterPhase(BallSessionPhase::Hide);
      }
      break;
    }

    case BallSessionPhase::Hide: {
      out.desiredPetState = HamsterState::Peek;
      const float basePeekYaw = exitRight ? (kPi * 0.70f) : (-kPi * 0.70f);
      out.hasTargetYaw = true;
      out.targetYaw = basePeekYaw + std::sin(phaseTime * 1.4f) * 0.05f;

      const float tuckOutX = exitRight ? (width + 36.0f * effScale) : (-36.0f * effScale);
      const float peekX = exitRight ? (width - kHidePeekOffsetPx * effScale) : (kHidePeekOffsetPx * effScale);

      out.hasMoveTargetX = true;
      if (phaseTime < 0.65f) {
        out.moveTargetX = peekX;
      } else if (phaseTime < 1.55f) {
        out.moveTargetX = tuckOutX;
      } else {
        returnStep_ = ReturnStep::Walk;
        returnRelaxDoneHeart_ = false;
        returnTargetX_ = clampf(
            width * (exitRight ? 0.78f : 0.22f),
            120.0f * effScale,
            width - 120.0f * effScale);
        enterPhase(BallSessionPhase::Return);
      }
      break;
    }

    case BallSessionPhase::Return: {
      if (returnStep_ == ReturnStep::Walk) {
        const float rem = returnTargetX_ - petX;
        if (std::abs(rem) > 12.0f * effScale) {
          const float walkDir = (rem >= 0.0f) ? 1.0f : -1.0f;
          out.desiredPetState = HamsterState::Walk;
          out.hasMoveTargetX = true;
          out.moveTargetX = returnTargetX_;
          out.moveSpeedPx = kWalkSpeedPx * 1.15f * effScale;
          out.hasTargetYaw = true;
          out.targetYaw = walkDir * kPi * 0.5f;
        } else {
          returnStep_ = ReturnStep::Turn;
          phaseTime = 0.0f;
        }
      } else if (returnStep_ == ReturnStep::Turn) {
        out.desiredPetState = HamsterState::Idle;
        out.hasTargetYaw = true;
        out.targetYaw = 0.0f;
        if (phaseTime >= 0.38f) {
          returnStep_ = ReturnStep::Relax;
          phaseTime = 0.0f;
        }
      } else {
        out.desiredPetState = HamsterState::Sniff;
        out.hasTargetYaw = true;
        out.targetYaw = 0.0f;
        out.sniffBoost = 0.5f;
        if (!returnRelaxDoneHeart_ && phaseTime >= 0.22f) {
          returnRelaxDoneHeart_ = true;
          out.emitHeart = true;
        }
        if (phaseTime >= 0.85f) {
          enterPhase(BallSessionPhase::Idle);
          out.finishedToIdle = true;
        }
      }
      break;
    }

    case BallSessionPhase::Idle:
    default:
      break;
  }

  out.phase = phase;
  return out;
}

// --- KickBallController ---

namespace {

constexpr float kKickFixedSubstepSec = 1.0f / 120.0f;

struct ArrivalRollStep {
  float wx = 0.0f;
  float wz = 0.0f;
  float vx = 0.0f;
  float vz = 0.0f;
  float dTheta = 0.0f;
  bool stopped = false;
};

ArrivalRollStep advanceKickArrivalRoll(
    float wx,
    float wz,
    float vx,
    float vz,
    float subDt,
    float decel,
    float viscDamp,
    int curveSign,
    float curveRate,
    float v0) {
  const float speed = std::hypot(vx, vz);
  if (speed <= 0.05f) {
    return {wx, wz, 0.0f, 0.0f, 0.0f, true};
  }
  const float dTheta = static_cast<float>(curveSign) * curveRate * clampf(speed / std::max(1.0f, v0), 0.0f, 1.0f) * subDt;
  const float c = std::cos(dTheta);
  const float s = std::sin(dTheta);
  const float rotVx = vx * c - vz * s;
  const float rotVz = vx * s + vz * c;

  const float decelRate = decel + viscDamp * speed;
  const float nextSpeed = std::max(0.0f, speed - decelRate * subDt);
  const float scaleFactor = nextSpeed / speed;
  const float nextVx = rotVx * scaleFactor;
  const float nextVz = rotVz * scaleFactor;

  const float nextWx = wx + 0.5f * (vx + nextVx) * subDt;
  const float nextWz = wz + 0.5f * (vz + nextVz) * subDt;
  return {nextWx, nextWz, nextVx, nextVz, dTheta, nextSpeed <= 0.05f};
}

void solveKickArrivalInitialVelocity(
    float startWx,
    float startWz,
    float targetWx,
    float targetWz,
    float decel,
    float viscDamp,
    int curveSign,
    float curveRate,
    float& outV0,
    float& outAngle) {
  const float dx = targetWx - startWx;
  const float dz = targetWz - startWz;
  const float targetDist = std::max(40.0f, std::hypot(dx, dz));
  const float targetAng = std::atan2(dz, dx);

  float v0 = std::sqrt(2.0f * decel * targetDist) * 1.08f;
  float angle = targetAng - static_cast<float>(curveSign) * 0.14f;

  for (int iter = 0; iter < 7; ++iter) {
    float sx = startWx;
    float sz = startWz;
    float svx = v0 * std::cos(angle);
    float svz = v0 * std::sin(angle);
    const float vRef = v0;

    for (int step = 0; step < 420; ++step) {
      const ArrivalRollStep res = advanceKickArrivalRoll(
          sx, sz, svx, svz, kKickFixedSubstepSec, decel, viscDamp, curveSign, curveRate, vRef);
      sx = res.wx;
      sz = res.wz;
      svx = res.vx;
      svz = res.vz;
      if (res.stopped) break;
    }

    const float actDx = sx - startWx;
    const float actDz = sz - startWz;
    const float actDist = std::max(10.0f, std::hypot(actDx, actDz));
    const float actAng = std::atan2(actDz, actDx);

    v0 *= std::pow(targetDist / actDist, 0.54f);
    const float angErr = std::atan2(std::sin(targetAng - actAng), std::cos(targetAng - actAng));
    angle += angErr * 0.9f;
  }

  outV0 = v0;
  outAngle = angle;
}

} // namespace

KickBallController::PerspectiveParams KickBallController::getPerspectiveParams(
    float width,
    float height,
    float floorY,
    float effScale) const {
  PerspectiveParams p{};
  p.camX = width * 0.5f;
  p.camHeightPx = std::max(190.0f * effScale, height * 0.34f);
  p.camY = floorY - p.camHeightPx;
  p.focalZ = std::max(760.0f, width * 0.74f);
  p.zGlass = p.focalZ * 0.67f;
  p.rWorld = kBallRadiusPx * effScale;
  return p;
}

KickBallController::BallProjection KickBallController::projectBall(
    float width,
    float height,
    float floorY,
    float effScale) const {
  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  const float denom = std::max(p.focalZ * 0.24f, p.focalZ - wz_);
  const float pScale = p.focalZ / denom;
  const float screenX = p.camX + (wx_ - p.camX) * pScale;
  const float screenY = p.camY + (p.camHeightPx - wy_) * pScale;
  const float projRadiusPx = p.rWorld * pScale;

  const float shadowX = screenX;
  const float rawShadowY = p.camY + p.camHeightPx * pScale + 1.5f * effScale * pScale;
  const float heightFade = clampf(1.0f - wy_ / (280.0f * effScale), 0.16f, 1.0f);
  const float heightSpread = 1.0f + clampf(wy_ / (190.0f * effScale), 0.0f, 0.95f);
  const float depthAlphaFade = (wz_ >= 0.0f)
      ? clampf(1.0f - std::max(0.0f, rawShadowY - (floorY + 8.0f * effScale)) / (24.0f * effScale), 0.0f, 1.0f)
      : clampf(pScale * 1.18f, 0.16f, 1.0f);

  const float centerY = screenY - projRadiusPx;
  const float margin = projRadiusPx + 22.0f * effScale;

  BallProjection out{};
  out.screenX = screenX;
  out.screenY = screenY;
  out.pScale = pScale;
  out.projRadiusPx = projRadiusPx;
  out.shadowX = shadowX;
  out.shadowY = rawShadowY;
  out.shadowRx = projRadiusPx * 0.96f * heightSpread;
  out.shadowRy = projRadiusPx * 0.29f * heightSpread;
  out.shadowAlpha = 0.25f * heightFade * depthAlphaFade;
  out.inFront = (wz_ >= -22.0f * effScale);
  out.isOutsideScreen = (screenX < -margin || screenX > width + margin ||
                         centerY < -margin || centerY > height + margin);
  return out;
}

void KickBallController::enterPhase(KickBallPhase next) {
  phase = next;
  phaseTime = 0.0f;
}

void KickBallController::getSquashComponents(float& outSx, float& outSy, float& outSz) const {
  const float amt = clampf(squashAmt_, -0.22f, 0.28f);
  if (std::abs(amt) < 0.001f) {
    outSx = 1.0f;
    outSy = 1.0f;
    outSz = 1.0f;
    return;
  }
  const float comp = clampf(1.0f - amt, 0.72f, 1.24f);
  const float bulge = 1.0f / std::sqrt(comp);
  if (squashAxisZ_) {
    outSx = bulge;
    outSy = bulge;
    outSz = comp;
  } else {
    outSx = bulge;
    outSy = comp;
    outSz = bulge;
  }
}

void KickBallController::syncBallEntity(
    BallEntity& ball,
    float width,
    float height,
    float floorY,
    float effScale) const {
  const BallProjection proj = projectBall(width, height, floorY, effScale);
  float sx = 1.0f, sy = 1.0f, sz = 1.0f;
  getSquashComponents(sx, sy, sz);
  ball.x = proj.screenX;
  ball.y = proj.screenY;
  ball.vx = vx_;
  ball.vy = -vy_;
  ball.vz = vz_;
  ball.wx = wx_;
  ball.wy = wy_;
  ball.wz = wz_;
  ball.rotX = rotX_;
  ball.rotY = rotY_;
  ball.rotZ = rotZ_;
  ball.renderScale = proj.pScale;
  ball.squashX = sx;
  ball.squashY = sy;
  ball.squashZ = sz;
  ball.hasShadow = true;
  ball.shadowX = proj.shadowX;
  ball.shadowY = proj.shadowY;
  ball.shadowRx = proj.shadowRx;
  ball.shadowRy = proj.shadowRy;
  ball.shadowAlpha = proj.shadowAlpha;
  ball.inFront = proj.inFront;
}

bool KickBallController::startSession(
    float petX,
    float width,
    float height,
    float floorY,
    float effScale,
    BallEntity& ball,
    std::mt19937& rng) {
  if (phase != KickBallPhase::Idle) return false;

  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  entryRight = (petX < width * 0.48f);
  exitRight = !entryRight;
  const float enterDir = entryRight ? -1.0f : 1.0f;
  const float exitDir = -enterDir;

  const float startWz = -p.focalZ * 0.30f;
  const float startPScale = p.focalZ / (p.focalZ - startWz);
  const float startScreenX = entryRight ? (width + p.rWorld * 2.1f) : (-p.rWorld * 2.1f);
  const float startWx = p.camX + (startScreenX - p.camX) / startPScale;

  settleWz_ = 34.0f * effScale;
  settleWx_ = clampf(
      petX - enterDir * (92.0f + nextFloat01(rng) * 18.0f) * effScale,
      145.0f * effScale,
      width - 145.0f * effScale);

  kickAimYaw_ = exitDir * 0.28f;
  kickSide = (exitDir > 0.0f) ? -1 : 1;
  const float unitPx = kBasePetHeightPx * effScale;
  const float contactLocalX = static_cast<float>(kickSide) * 0.085f;
  const float contactLocalZ = 0.295f;
  const float cosY = std::cos(kickAimYaw_);
  const float sinY = std::sin(kickAimYaw_);
  const float footWorldOffsetX = (contactLocalX * cosY + contactLocalZ * sinY) * unitPx;
  kickSpotX_ = clampf(settleWx_ - footWorldOffsetX, 72.0f * effScale, width - 72.0f * effScale);

  const float straightDist = std::hypot(settleWx_ - startWx, settleWz_ - startWz);
  const float targetRollDur = clampf(1.58f + straightDist / (2100.0f * effScale), 1.58f, 2.02f);
  arrivalViscDamp_ = 0.16f;
  arrivalDecel_ = clampf(
      (2.0f * straightDist) / (targetRollDur * targetRollDur) * 0.88f,
      230.0f * effScale,
      540.0f * effScale);
  arrivalCurveSign_ = (enterDir > 0.0f) ? -1 : 1;
  const float totalCurveRad = 0.26f + nextFloat01(rng) * 0.08f;
  arrivalCurveRate_ = (2.0f * totalCurveRad) / targetRollDur;

  float v0 = 800.0f;
  float angle = 0.0f;
  solveKickArrivalInitialVelocity(
      startWx, startWz, settleWx_, settleWz_,
      arrivalDecel_, arrivalViscDamp_, arrivalCurveSign_, arrivalCurveRate_,
      v0, angle);
  arrivalV0_ = v0;

  wx_ = startWx;
  wy_ = 0.0f;
  wz_ = startWz;
  vx_ = v0 * std::cos(angle);
  vy_ = 0.0f;
  vz_ = v0 * std::sin(angle);

  rotX_ = 0.0f;
  rotY_ = 0.0f;
  rotZ_ = 0.0f;
  spinX_ = vz_ / p.rWorld;
  spinY_ = 0.0f;
  spinZ_ = vx_ / p.rWorld;

  squashAxisZ_ = true;
  squashAmt_ = 0.0f;
  squashVel_ = 0.0f;
  physicsAccum_ = 0.0f;
  contactLaunched_ = false;
  bounceCount_ = 0;
  impactHeartIssued_ = false;
  exitHeartIssued_ = false;
  glassImpactTriggered_ = false;
  rollExitElapsed_ = 0.0f;
  sparkleEvent_ = false;
  glassImpactPulse = BallGlassImpactPulse{};

  phase = KickBallPhase::CornerEnter;
  phaseTime = 0.0f;

  ball = BallEntity{};
  ball.active = true;
  ball.dragging = false;
  syncBallEntity(ball, width, height, floorY, effScale);
  return true;
}

void KickBallController::cancelCleanly(BallEntity* ball) {
  phase = KickBallPhase::Idle;
  phaseTime = 0.0f;
  physicsAccum_ = 0.0f;
  contactLaunched_ = false;
  squashAmt_ = 0.0f;
  squashVel_ = 0.0f;
  glassImpactPulse.active = false;
  if (ball) {
    *ball = BallEntity{};
  }
}

void KickBallController::launchBallFromKick(float width, float height, float floorY, float effScale) {
  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  const float exitDir = exitRight ? 1.0f : -1.0f;

  constexpr float flyDur = 0.46f;
  const float gravity = 1680.0f * effScale;
  const float targetGlassWx = p.camX + exitDir * std::min(width * 0.09f, 115.0f * effScale);
  const float targetGlassWy = p.camHeightPx * 1.12f;

  vx_ = (targetGlassWx - wx_) / flyDur;
  vy_ = (targetGlassWy - wy_ + 0.5f * gravity * flyDur * flyDur) / flyDur;
  vz_ = (p.zGlass - wz_) / flyDur;

  spinX_ = (vz_ / p.rWorld) * 0.9f;
  spinY_ = exitDir * 6.5f;
  spinZ_ = (vx_ / p.rWorld) * 0.8f + exitDir * 3.2f;

  squashAxisZ_ = true;
  squashAmt_ = 0.14f;
  squashVel_ = -1.6f;

  const BallProjection proj = projectBall(width, height, floorY, effScale);
  sparkleEvent_ = true;
  sparkleX_ = proj.screenX;
  sparkleY_ = proj.screenY - proj.projRadiusPx;
}

void KickBallController::triggerScreenGlassRebound(
    float width,
    float height,
    float floorY,
    float effScale) {
  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  const float exitDir = exitRight ? 1.0f : -1.0f;

  wz_ = p.zGlass;
  glassImpactTriggered_ = true;

  const BallProjection projAtImpact = projectBall(width, height, floorY, effScale);
  glassImpactPulse.active = true;
  glassImpactPulse.x = projAtImpact.screenX;
  glassImpactPulse.y = projAtImpact.screenY - projAtImpact.projRadiusPx;
  glassImpactPulse.radiusPx = projAtImpact.projRadiusPx;
  glassImpactPulse.age = 0.0f;
  glassImpactPulse.maxAge = 0.34f;

  squashAxisZ_ = true;
  squashAmt_ = 0.24f;
  squashVel_ = -1.9f;

  constexpr float zRestitution = 0.84f;
  vz_ = -std::max(920.0f * effScale, std::abs(vz_) * zRestitution);
  vy_ = std::min(vy_ * 0.16f, 45.0f * effScale) - 85.0f * effScale;

  const float exitDepth = -p.focalZ * 0.68f;
  const float exitPScale = p.focalZ / (p.focalZ - exitDepth);
  const float targetExitScreenX = exitRight ? (width + p.rWorld * 2.6f) : (-p.rWorld * 2.6f);
  const float targetExitWx = p.camX + (targetExitScreenX - p.camX) / exitPScale;
  constexpr float estReboundTime = 1.48f;
  vx_ = (targetExitWx - wx_) / estReboundTime;

  spinX_ = (vz_ / p.rWorld) * 0.72f;
  spinY_ = -spinY_ * 0.65f + exitDir * 4.5f;
  spinZ_ = (vx_ / p.rWorld) * 0.9f;
  bounceCount_ = 0;
}

void KickBallController::stepPhysicsSubstep(
    float subDt,
    float width,
    float height,
    float floorY,
    float effScale,
    BallEntity& ball) {
  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  const float gravity = 1680.0f * effScale;

  const float springF = -260.0f * squashAmt_ - 18.0f * squashVel_;
  squashVel_ += springF * subDt;
  squashAmt_ = clampf(squashAmt_ + squashVel_ * subDt, -0.18f, 0.28f);

  if (isBallPreLaunch()) {
    wy_ = 0.0f;
    vy_ = 0.0f;
    const ArrivalRollStep step = advanceKickArrivalRoll(
        wx_, wz_, vx_, vz_, subDt,
        arrivalDecel_, arrivalViscDamp_, arrivalCurveSign_, arrivalCurveRate_, arrivalV0_);
    const float dxStep = step.wx - wx_;
    const float dzStep = step.wz - wz_;
    wx_ = step.wx;
    wz_ = step.wz;
    vx_ = step.vx;
    vz_ = step.vz;
    rotZ_ += dxStep / p.rWorld;
    rotX_ += dzStep / p.rWorld;
    rotY_ += step.dTheta * 0.65f;
    return;
  }

  if (!ball.active) return;

  const bool airborne = (wy_ > 0.01f || vy_ > 0.01f);
  if (airborne) {
    vy_ -= gravity * subDt;
    const float airDrag = std::exp(-0.16f * subDt);
    vx_ *= airDrag;
    vz_ *= airDrag;
    wy_ += vy_ * subDt;
    wx_ += vx_ * subDt;
    wz_ += vz_ * subDt;

    rotX_ += spinX_ * subDt;
    rotY_ += spinY_ * subDt;
    rotZ_ += spinZ_ * subDt;
  } else {
    wy_ = 0.0f;
    vy_ = 0.0f;
    wx_ += vx_ * subDt;
    wz_ += vz_ * subDt;

    const float rollResist = std::exp(-0.24f * subDt);
    vx_ *= rollResist;
    vz_ *= rollResist;

    if (phase == KickBallPhase::ReboundBounceAndRoll) {
      const float exitDir = exitRight ? 1.0f : -1.0f;
      const float minVx = 240.0f * effScale;
      if (std::abs(vx_) < minVx) {
        vx_ = exitDir * minVx;
      }
      if (vz_ > -180.0f * effScale) {
        vz_ = lerpf(vz_, -240.0f * effScale, 1.0f - std::exp(-2.2f * subDt));
      }
    }

    rotZ_ += (vx_ / p.rWorld) * subDt;
    rotX_ += (vz_ / p.rWorld) * subDt;
    rotY_ += spinY_ * 0.25f * subDt;
  }

  if (wy_ <= 0.0f) {
    wy_ = 0.0f;
    if (vy_ < -95.0f * effScale) {
      const float impactSpeed = std::abs(vy_);
      vy_ = impactSpeed * 0.54f;
      vx_ *= 0.93f;
      vz_ *= 0.93f;
      bounceCount_ += 1;

      squashAxisZ_ = false;
      squashAmt_ = clampf(impactSpeed / (820.0f * effScale), 0.06f, 0.18f);
      squashVel_ = -1.2f;

      spinZ_ = vx_ / p.rWorld;
      spinX_ = vz_ / p.rWorld;
      spinY_ *= 0.65f;
    } else {
      vy_ = 0.0f;
    }
  }

  if (phase == KickBallPhase::FlyToScreen && wz_ >= p.zGlass) {
    triggerScreenGlassRebound(width, height, floorY, effScale);
    enterPhase(KickBallPhase::ScreenImpact);
  }
}

KickBallOutput KickBallController::step(
    float dt,
    float petX,
    float width,
    float height,
    float floorY,
    float effScale,
    BallEntity& ball,
    bool suspendedByUser) {
  KickBallOutput out{};
  out.phase = phase;
  out.kickSide = kickSide;
  out.glassImpactPulse = glassImpactPulse;

  if (phase == KickBallPhase::Idle) {
    return out;
  }

  phaseTime += dt;

  if (glassImpactPulse.active) {
    glassImpactPulse.age += dt;
    if (glassImpactPulse.age >= glassImpactPulse.maxAge) {
      glassImpactPulse.active = false;
    }
  }

  physicsAccum_ += dt;
  int steps = 0;
  while (physicsAccum_ >= kKickFixedSubstepSec && steps < 24) {
    physicsAccum_ -= kKickFixedSubstepSec;
    steps += 1;
    stepPhysicsSubstep(kKickFixedSubstepSec, width, height, floorY, effScale, ball);
  }

  if (sparkleEvent_) {
    sparkleEvent_ = false;
    out.emitSparkle = true;
    out.sparkleX = sparkleX_;
    out.sparkleY = sparkleY_;
  }

  syncBallEntity(ball, width, height, floorY, effScale);

  if (suspendedByUser && isBallPreLaunch()) {
    out.phase = phase;
    out.glassImpactPulse = glassImpactPulse;
    return out;
  }

  const PerspectiveParams p = getPerspectiveParams(width, height, floorY, effScale);
  const float distToSettle = std::hypot(wx_ - settleWx_, wz_ - settleWz_);
  const float rollSpeed = std::hypot(vx_, vz_);
  const float estStopSec = (arrivalDecel_ > 1.0f) ? (rollSpeed / arrivalDecel_) : 0.0f;

  switch (phase) {
    case KickBallPhase::CornerEnter: {
      out.desiredPetState = HamsterState::Idle;
      const BallProjection proj = projectBall(width, height, floorY, effScale);
      const bool insideEdge = (proj.screenX > -p.rWorld * 0.3f && proj.screenX < width + p.rWorld * 0.3f);
      if ((insideEdge && phaseTime >= 0.14f) || phaseTime >= 0.45f) {
        enterPhase(KickBallPhase::NoticeAndApproach);
      }
      break;
    }

    case KickBallPhase::NoticeAndApproach: {
      const float remX = kickSpotX_ - petX;
      const float absRem = std::abs(remX);
      if (phaseTime < 0.22f) {
        out.desiredPetState = HamsterState::Sniff;
        const float dirToBall = (wx_ >= petX) ? 1.0f : -1.0f;
        out.hasTargetYaw = true;
        out.targetYaw = dirToBall * 0.48f;
      } else if (absRem > 10.0f * effScale && phaseTime < 2.6f) {
        const float walkDir = (remX >= 0.0f) ? 1.0f : -1.0f;
        out.desiredPetState = HamsterState::Walk;
        out.hasMoveTargetX = true;
        out.moveTargetX = kickSpotX_;
        out.moveSpeedPx = kWalkSpeedPx * 1.38f * effScale;
        out.hasTargetYaw = true;
        out.targetYaw = walkDir * kPi * 0.44f;
      } else {
        out.desiredPetState = HamsterState::Idle;
        out.hasTargetYaw = true;
        out.targetYaw = kickAimYaw_;
        const bool ballInWindow =
            (estStopSec <= 0.56f && distToSettle <= 155.0f * effScale) ||
            (rollSpeed <= 1.0f && distToSettle <= 30.0f * effScale);
        if (ballInWindow || phaseTime >= 3.0f) {
          enterPhase(KickBallPhase::PrepareStance);
        }
      }
      break;
    }

    case KickBallPhase::PrepareStance: {
      constexpr float dur = 0.22f;
      out.desiredPetState = HamsterState::KickBall;
      out.kickPosePhase = KickPosePhase::Prepare;
      out.kickPoseProgress = clampf(phaseTime / dur, 0.0f, 1.0f);
      out.hasTargetYaw = true;
      out.targetYaw = kickAimYaw_;
      if (phaseTime >= dur) {
        enterPhase(KickBallPhase::KickWindup);
      }
      break;
    }

    case KickBallPhase::KickWindup: {
      constexpr float dur = 0.28f;
      out.desiredPetState = HamsterState::KickBall;
      out.kickPosePhase = KickPosePhase::Windup;
      out.kickPoseProgress = clampf(phaseTime / dur, 0.0f, 1.0f);
      out.hasTargetYaw = true;
      out.targetYaw = kickAimYaw_;
      const bool ballReadyToStrike =
          (distToSettle <= 32.0f * effScale && rollSpeed <= 65.0f * effScale) ||
          rollSpeed <= 1.0f ||
          phaseTime >= 1.25f;
      if (phaseTime >= dur && ballReadyToStrike) {
        enterPhase(KickBallPhase::KickStrike);
      }
      break;
    }

    case KickBallPhase::KickStrike: {
      constexpr float dur = 0.14f;
      const float prog = clampf(phaseTime / dur, 0.0f, 1.0f);
      out.desiredPetState = HamsterState::KickBall;
      out.kickPosePhase = KickPosePhase::Strike;
      out.kickPoseProgress = prog;
      out.hasTargetYaw = true;
      out.targetYaw = kickAimYaw_;

      if (!contactLaunched_ && prog >= 0.92f) {
        contactLaunched_ = true;
        launchBallFromKick(width, height, floorY, effScale);
        syncBallEntity(ball, width, height, floorY, effScale);
        if (sparkleEvent_) {
          sparkleEvent_ = false;
          out.emitSparkle = true;
          out.sparkleX = sparkleX_;
          out.sparkleY = sparkleY_;
        }
        enterPhase(KickBallPhase::KickFollowThrough);
      }
      break;
    }

    case KickBallPhase::KickFollowThrough: {
      constexpr float dur = 0.34f;
      out.desiredPetState = HamsterState::KickBall;
      out.kickPosePhase = KickPosePhase::FollowThrough;
      out.kickPoseProgress = clampf(phaseTime / dur, 0.0f, 1.0f);
      out.hasTargetYaw = true;
      out.targetYaw = kickAimYaw_;
      if (phaseTime >= dur) {
        enterPhase(KickBallPhase::FlyToScreen);
      }
      break;
    }

    case KickBallPhase::FlyToScreen: {
      out.desiredPetState = HamsterState::KickBall;
      out.kickPosePhase = KickPosePhase::Recover;
      out.kickPoseProgress = clampf(phaseTime / 0.32f, 0.0f, 1.0f);
      out.hasTargetYaw = true;
      out.targetYaw = kickAimYaw_ * 0.65f;
      if (phaseTime >= 1.2f && !glassImpactTriggered_) {
        triggerScreenGlassRebound(width, height, floorY, effScale);
        enterPhase(KickBallPhase::ScreenImpact);
      }
      break;
    }

    case KickBallPhase::ScreenImpact: {
      out.desiredPetState = HamsterState::Idle;
      out.hasTargetYaw = true;
      out.targetYaw = clampf(kickAimYaw_ * 0.45f, -0.35f, 0.35f);
      if (!impactHeartIssued_) {
        impactHeartIssued_ = true;
        out.emitSparkle = true;
        out.sparkleX = glassImpactPulse.x;
        out.sparkleY = glassImpactPulse.y;
      }
      if (phaseTime >= 0.14f) {
        enterPhase(KickBallPhase::ReboundBounceAndRoll);
      }
      break;
    }

    case KickBallPhase::ReboundBounceAndRoll: {
      out.desiredPetState = HamsterState::Idle;
      const float exitDir = exitRight ? 1.0f : -1.0f;
      out.hasTargetYaw = true;
      out.targetYaw = exitDir * 0.38f;

      if (!exitHeartIssued_ && bounceCount_ >= 1) {
        exitHeartIssued_ = true;
        out.emitHeart = true;
      }

      const BallProjection proj = projectBall(width, height, floorY, effScale);
      rollExitElapsed_ += dt;
      if (ball.active && (proj.isOutsideScreen || rollExitElapsed_ >= 4.2f)) {
        ball.active = false;
        ball.vx = 0.0f;
        ball.vy = 0.0f;
        ball.vz = 0.0f;
        enterPhase(KickBallPhase::PetRecover);
      }
      break;
    }

    case KickBallPhase::PetRecover: {
      out.desiredPetState = HamsterState::Idle;
      out.hasTargetYaw = true;
      out.targetYaw = 0.0f;
      if (phaseTime >= 0.55f) {
        cancelCleanly(&ball);
        out.finishedToIdle = true;
      }
      break;
    }

    case KickBallPhase::Idle:
    default:
      break;
  }

  out.phase = phase;
  out.kickSide = kickSide;
  out.glassImpactPulse = glassImpactPulse;
  return out;
}

} // namespace ponpon
