#include "ponpon_poses.hpp"

#include <algorithm>
#include <cmath>

namespace ponpon {
namespace {

Vec3 rotateXZ(const Vec3& p, float angle) {
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  return {
      p.x * c + p.z * s,
      p.y,
      -p.x * s + p.z * c,
  };
}

} // namespace

float smoothstep01(float u) {
  const float t = clampf(u, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float normalizeAngle(float rad) {
  if (!std::isfinite(rad)) return 0.0f;
  float a = std::fmod(rad + kPi, kTwoPi);
  if (a < 0.0f) a += kTwoPi;
  return a - kPi;
}

float lerpAngle(float a, float b, float t) {
  const float diff = normalizeAngle(b - a);
  return normalizeAngle(a + diff * t);
}

float smoothFactor(float speed, float dt) {
  return 1.0f - std::exp(-std::max(0.01f, speed) * std::max(0.0f, dt));
}

Vec3 clampGround(const Vec3& v) {
  return {v.x, std::max(0.018f, v.y), v.z};
}

HamsterPose lerpPoseAccurate(const HamsterPose& a, const HamsterPose& b, float rawT) {
  const float t = clampf(rawT, 0.0f, 1.0f);
  HamsterPose out{};
  out.upright = lerpf(a.upright, b.upright, t);
  out.sleepCurl = lerpf(a.sleepCurl, b.sleepCurl, t);
  out.dangle = lerpf(a.dangle, b.dangle, t);
  out.squash = lerpf(a.squash, b.squash, t);

  out.rumpPos = lerpVec3(a.rumpPos, b.rumpPos, t);
  out.rumpRadius = lerpVec3(a.rumpRadius, b.rumpRadius, t);
  out.midPos = lerpVec3(a.midPos, b.midPos, t);
  out.midRadius = lerpVec3(a.midRadius, b.midRadius, t);
  out.chestPos = lerpVec3(a.chestPos, b.chestPos, t);
  out.chestRadius = lerpVec3(a.chestRadius, b.chestRadius, t);
  out.bellyPos = lerpVec3(a.bellyPos, b.bellyPos, t);
  out.bellyRadius = lerpVec3(a.bellyRadius, b.bellyRadius, t);

  out.headPos = lerpVec3(a.headPos, b.headPos, t);
  out.headYaw = lerpAngle(a.headYaw, b.headYaw, t);
  out.headPitch = lerpf(a.headPitch, b.headPitch, t);
  out.headRoll = lerpf(a.headRoll, b.headRoll, t);
  out.neckYaw = lerpAngle(a.neckYaw, b.neckYaw, t);
  out.neckPitch = lerpf(a.neckPitch, b.neckPitch, t);
  out.torsoYaw = lerpAngle(a.torsoYaw, b.torsoYaw, t);
  out.torsoPitch = lerpf(a.torsoPitch, b.torsoPitch, t);
  out.torsoRoll = lerpf(a.torsoRoll, b.torsoRoll, t);
  out.cheekPuff = lerpf(a.cheekPuff, b.cheekPuff, t);

  out.earTwitchL = lerpf(a.earTwitchL, b.earTwitchL, t);
  out.earTwitchR = lerpf(a.earTwitchR, b.earTwitchR, t);

  out.eyeClose = lerpf(a.eyeClose, b.eyeClose, t);
  out.eyeOpen = lerpf(a.eyeOpen, b.eyeOpen, t);
  out.eyeGazeX = lerpf(a.eyeGazeX, b.eyeGazeX, t);
  out.eyeGazeY = lerpf(a.eyeGazeY, b.eyeGazeY, t);
  out.happyEyes = lerpf(a.happyEyes, b.happyEyes, t);

  out.sniffBob = lerpf(a.sniffBob, b.sniffBob, t);
  out.chewPhase = lerpf(a.chewPhase, b.chewPhase, t);
  out.breathPhase = lerpf(a.breathPhase, b.breathPhase, t);

  out.frontShoulderL = lerpVec3(a.frontShoulderL, b.frontShoulderL, t);
  out.frontShoulderR = lerpVec3(a.frontShoulderR, b.frontShoulderR, t);
  out.frontElbowL = lerpVec3(a.frontElbowL, b.frontElbowL, t);
  out.frontElbowR = lerpVec3(a.frontElbowR, b.frontElbowR, t);
  out.frontPawL = clampGround(lerpVec3(a.frontPawL, b.frontPawL, t));
  out.frontPawR = clampGround(lerpVec3(a.frontPawR, b.frontPawR, t));
  out.frontPawInward = lerpf(a.frontPawInward, b.frontPawInward, t);

  out.hindHipL = lerpVec3(a.hindHipL, b.hindHipL, t);
  out.hindHipR = lerpVec3(a.hindHipR, b.hindHipR, t);
  out.hindPawL = clampGround(lerpVec3(a.hindPawL, b.hindPawL, t));
  out.hindPawR = clampGround(lerpVec3(a.hindPawR, b.hindPawR, t));

  out.tailPos = lerpVec3(a.tailPos, b.tailPos, t);
  out.tailDir = lerpVec3(a.tailDir, b.tailDir, t);

  out.heldSeedAmount = lerpf(a.heldSeedAmount, b.heldSeedAmount, t);
  out.heldSeedSpin = lerpf(a.heldSeedSpin, b.heldSeedSpin, t);
  out.heldSeedPos = lerpVec3(a.heldSeedPos, b.heldSeedPos, t);
  out.heldSeedTilt = lerpf(a.heldSeedTilt, b.heldSeedTilt, t);
  out.seedBite = lerpf(a.seedBite, b.seedBite, t);
  out.mouthOpen = lerpf(a.mouthOpen, b.mouthOpen, t);
  return out;
}

HamsterPose createSleepPose() {
  HamsterPose p = createQuadrupedPose();
  p.upright = 0.06f;
  p.sleepCurl = 1.0f;
  p.rumpPos = {-0.042f, 0.184f, -0.140f};
  p.rumpRadius = {0.268f, 0.174f, 0.235f};
  p.midPos = {-0.016f, 0.194f, 0.010f};
  p.midRadius = {0.250f, 0.176f, 0.220f};
  p.chestPos = {0.010f, 0.178f, 0.140f};
  p.chestRadius = {0.212f, 0.150f, 0.180f};
  p.bellyPos = {0.0f, 0.116f, 0.0f};
  p.bellyRadius = {0.245f, 0.090f, 0.260f};

  p.headPos = {0.028f, 0.192f, 0.220f};
  p.headYaw = 0.20f;
  p.headPitch = -0.07f;
  p.headRoll = -0.12f;
  p.cheekPuff = 0.16f;

  p.eyeClose = 1.0f;
  p.eyeOpen = 0.0f;
  p.eyeGazeX = 0.0f;
  p.eyeGazeY = -0.05f;
  p.happyEyes = 0.24f;

  p.frontPawL = {-0.105f, 0.020f, 0.210f};
  p.frontPawR = {0.105f, 0.020f, 0.210f};
  p.hindPawL = {-0.160f, 0.020f, -0.140f};
  p.hindPawR = {0.160f, 0.020f, -0.140f};
  return p;
}

HamsterPose createDanglePose(float timeSec, const DanglePoseOptions& options) {
  HamsterPose p = createUprightPose();
  const float stateTime = options.stateTime;
  const float dragNorm = clampf(options.dragVx / 520.0f, -1.0f, 1.0f);
  const bool isPickup = (options.state == HamsterState::Pickup);
  const bool isFall = (options.state == HamsterState::Fall);

  const float grabBurst = isPickup ? std::exp(-stateTime * 2.8f) : std::exp(-stateTime * 1.4f) * 0.45f;
  const float swingFactor = clampf(std::abs(dragNorm), 0.0f, 1.0f);
  const float energy = 1.0f + 0.38f * grabBurst + 0.28f * swingFactor;

  const float w1 = std::sin(timeSec * 11.8f);
  const float w2 = std::sin(timeSec * 6.4f + 0.7f);
  const float kickL = std::sin(timeSec * 15.6f) * 0.054f * energy;
  const float kickR = std::sin(timeSec * 15.6f + kPi) * 0.054f * energy;
  const float waveArmL = std::sin(timeSec * 13.8f) * 0.044f * energy;
  const float waveArmR = std::sin(timeSec * 13.8f + kPi * 0.85f) * 0.044f * energy;

  const float chestSway = w1 * 0.010f;
  const float midSway = w1 * 0.022f + w2 * 0.008f;
  const float rumpSway = w1 * 0.036f + w2 * 0.012f;

  p.upright = 0.92f;
  p.dangle = 1.0f;

  p.rumpPos = {rumpSway, 0.194f + std::abs(w1) * 0.009f, -0.02f};
  p.rumpRadius = {0.268f, 0.214f, 0.234f};
  p.midPos = {midSway, 0.340f, 0.0f};
  p.midRadius = {0.236f, 0.198f, 0.205f};
  p.chestPos = {chestSway, 0.466f, 0.015f};
  p.chestRadius = {0.200f, 0.158f, 0.178f};
  p.bellyPos = {midSway * 0.85f, 0.238f, 0.058f};
  p.bellyRadius = {0.240f, 0.200f, 0.192f};

  p.headPos = {chestSway * 0.45f, 0.608f, 0.040f};
  p.headPitch = isFall ? (-0.10f + 0.03f * w2)
                       : (0.055f + 0.055f * grabBurst + 0.045f * std::sin(timeSec * 5.2f));
  p.headYaw = w2 * 0.18f + dragNorm * 0.14f;
  p.headRoll = -w1 * 0.11f - dragNorm * 0.09f;
  p.neckYaw = w2 * 0.08f + dragNorm * 0.06f;
  p.neckPitch = isFall ? -0.04f : 0.035f;
  p.cheekPuff = 0.11f;
  p.earTwitchL = 0.11f + 0.08f * std::sin(timeSec * 14.2f) + 0.06f * grabBurst;
  p.earTwitchR = 0.11f + 0.08f * std::sin(timeSec * 13.1f + 1.4f) + 0.06f * grabBurst;
  p.eyeClose = 0.0f;
  p.eyeOpen = 1.04f;
  p.eyeGazeX = 0.0f;
  p.eyeGazeY = isFall ? -0.12f : 0.06f;
  p.happyEyes = 0.0f;

  p.frontShoulderL = {-0.164f + chestSway, 0.432f, 0.102f};
  p.frontShoulderR = {0.164f + chestSway, 0.432f, 0.102f};
  p.frontElbowL = {
      -0.172f + chestSway - waveArmL * 0.45f,
      0.392f + std::max(0.0f, waveArmL) * 0.55f,
      0.146f,
  };
  p.frontElbowR = {
      0.172f + chestSway + waveArmR * 0.45f,
      0.392f + std::max(0.0f, waveArmR) * 0.55f,
      0.146f,
  };
  p.frontPawL = {
      -0.142f + chestSway - waveArmL * 0.85f,
      0.364f + waveArmL * 0.95f + 0.025f * grabBurst,
      0.194f + std::abs(waveArmL) * 0.35f,
  };
  p.frontPawR = {
      0.142f + chestSway + waveArmR * 0.85f,
      0.364f + waveArmR * 0.95f + 0.025f * grabBurst,
      0.194f + std::abs(waveArmR) * 0.35f,
  };

  p.hindHipL = {-0.155f + rumpSway, 0.145f, 0.048f};
  p.hindHipR = {0.155f + rumpSway, 0.145f, 0.048f};
  p.hindPawL = {
      -0.134f + rumpSway * 1.15f - kickL * 0.18f,
      0.020f + std::max(0.0f, kickL * 1.15f),
      0.145f + kickL * 0.65f,
  };
  p.hindPawR = {
      0.134f + rumpSway * 1.15f + kickR * 0.18f,
      0.020f + std::max(0.0f, kickR * 1.15f),
      0.145f + kickR * 0.65f,
  };

  p.tailPos = {rumpSway * 1.15f, 0.098f, -0.228f};
  p.tailDir = {w1 * 0.024f, -0.012f + 0.010f * w2, -0.030f};
  return p;
}

HamsterPose createGroomingPose(float timeSec) {
  HamsterPose p = createUprightPose();
  const float rubL = std::sin(timeSec * 13.0f);
  const float rubR = std::cos(timeSec * 13.0f);
  p.headPitch = -0.14f + 0.05f * std::sin(timeSec * 6.5f);
  p.headYaw = 0.12f * std::sin(timeSec * 3.2f);
  p.headRoll = 0.10f * std::sin(timeSec * 3.2f);
  p.eyeClose = 0.92f;
  p.eyeOpen = 0.08f;
  p.happyEyes = 0.25f;
  p.frontPawL = {-0.095f + 0.028f * rubL, 0.485f + 0.042f * rubR, 0.215f};
  p.frontPawR = {0.095f - 0.028f * rubL, 0.485f - 0.042f * rubR, 0.215f};
  return p;
}

HamsterPose createPettingPose(float timeSec, float lookYaw, PetRegion region) {
  HamsterPose p = createUprightPose();
  if (region == PetRegion::Back || region == PetRegion::Side) {
    const float leanSway = (region == PetRegion::Side) ? 0.045f * std::sin(timeSec * 2.4f) : 0.0f;
    p.squash = 0.024f + 0.008f * std::sin(timeSec * 3.1f);
    p.headYaw = lookYaw * 0.35f;
    p.headPitch = 0.03f + 0.02f * std::sin(timeSec * 3.8f);
    p.headRoll = 0.09f * std::sin(timeSec * 2.5f) + leanSway;
    p.torsoRoll = leanSway * 0.6f;
    p.eyeClose = 0.84f;
    p.eyeOpen = 0.16f;
    p.happyEyes = 0.45f;
    p.cheekPuff = 0.20f;
    p.earTwitchL = 0.08f * std::sin(timeSec * 5.2f);
    p.earTwitchR = 0.08f * std::cos(timeSec * 4.9f);
    p.frontPawL = {-0.108f, 0.328f, 0.208f};
    p.frontPawR = {0.108f, 0.328f, 0.208f};
    return p;
  }

  p.headYaw = lookYaw * 0.45f;
  p.headPitch = 0.075f + 0.025f * std::sin(timeSec * 4.2f);
  p.headRoll = 0.11f * std::sin(timeSec * 2.8f);
  p.eyeClose = 0.84f;
  p.eyeOpen = 0.16f;
  p.happyEyes = 0.45f;
  p.cheekPuff = 0.22f;
  p.earTwitchL = 0.10f * std::sin(timeSec * 6.0f);
  p.earTwitchR = 0.10f * std::cos(timeSec * 5.6f);
  p.frontPawL = {-0.110f, 0.335f, 0.210f};
  p.frontPawR = {0.110f, 0.335f, 0.210f};
  return p;
}

HamsterPose createHugAffectionPose(const HugPoseParams& params) {
  HamsterPose base = createUprightPose();
  const float u = smoothstep01(params.progress);

  const Vec3 restShoulderL = base.frontShoulderL;
  const Vec3 restShoulderR = base.frontShoulderR;
  const Vec3 restElbowL = base.frontElbowL;
  const Vec3 restElbowR = base.frontElbowR;
  const Vec3 restPawL = base.frontPawL;
  const Vec3 restPawR = base.frontPawR;

  const Vec3 noticeShoulderL = {-0.173f, 0.396f, 0.109f};
  const Vec3 noticeShoulderR = {0.173f, 0.396f, 0.109f};
  const Vec3 noticeElbowL = {-0.176f, 0.358f, 0.156f};
  const Vec3 noticeElbowR = {0.176f, 0.358f, 0.156f};
  const Vec3 noticePawL = {-0.136f, 0.348f, 0.218f};
  const Vec3 noticePawR = {0.136f, 0.348f, 0.218f};

  const Vec3 raiseMidShoulderL = {-0.176f, 0.400f, 0.114f};
  const Vec3 raiseMidShoulderR = {0.176f, 0.400f, 0.114f};
  const Vec3 raiseMidElbowL = {-0.208f, 0.384f, 0.162f};
  const Vec3 raiseMidElbowR = {0.208f, 0.384f, 0.162f};
  const Vec3 raiseMidPawL = {-0.184f, 0.412f, 0.228f};
  const Vec3 raiseMidPawR = {0.184f, 0.412f, 0.228f};

  const Vec3 openShoulderL = {-0.180f, 0.412f, 0.122f};
  const Vec3 openShoulderR = {0.180f, 0.412f, 0.122f};
  const Vec3 openElbowL = {-0.236f, 0.416f, 0.174f};
  const Vec3 openElbowR = {0.236f, 0.416f, 0.174f};
  const Vec3 openPawL = {-0.224f, 0.472f, 0.246f};
  const Vec3 openPawR = {0.224f, 0.472f, 0.246f};

  Vec3 shoulderL = restShoulderL;
  Vec3 shoulderR = restShoulderR;
  Vec3 elbowL = restElbowL;
  Vec3 elbowR = restElbowR;
  Vec3 pawL = restPawL;
  Vec3 pawR = restPawR;
  float pawInward = 0.0f;

  float chestShiftY = 0.0f;
  float chestShiftZ = 0.0f;
  float chestSwayX = 0.0f;
  float midSwayX = 0.0f;
  float hugTorsoPitch = 0.0f;
  float hugTorsoRoll = 0.0f;
  float hugHeadRoll = 0.0f;
  float hugHeadPitch = 0.0f;
  float sniff = 0.0f;
  float squash = 0.0f;
  float cheekPuff = 0.12f;
  float earL = params.earReactL;
  float earR = params.earReactR;

  switch (params.phase) {
    case HugAffectionPhase::NoticeAffection: {
      shoulderL = lerpVec3(restShoulderL, noticeShoulderL, u);
      shoulderR = lerpVec3(restShoulderR, noticeShoulderR, u);
      elbowL = lerpVec3(restElbowL, noticeElbowL, u);
      elbowR = lerpVec3(restElbowR, noticeElbowR, u);
      pawL = lerpVec3(restPawL, noticePawL, u);
      pawR = lerpVec3(restPawR, noticePawR, u);
      pawInward = 0.28f * u;
      chestShiftY = 0.010f * u;
      chestShiftZ = 0.008f * u;
      hugTorsoPitch = 0.032f * u;
      squash = -0.022f * std::sin(u * kPi);
      hugHeadPitch = 0.045f * u;
      hugHeadRoll = params.lookYaw * 0.12f * u + 0.045f * u;
      sniff = 0.38f * std::sin(params.wiggleTime * 11.0f) * u;
      earL += 0.095f * std::sin(u * kPi);
      earR += 0.095f * std::sin(u * kPi);
      break;
    }

    case HugAffectionPhase::RaiseForepaws: {
      shoulderL = lerpVec3(noticeShoulderL, raiseMidShoulderL, u);
      shoulderR = lerpVec3(noticeShoulderR, raiseMidShoulderR, u);
      elbowL = lerpVec3(noticeElbowL, raiseMidElbowL, u);
      elbowR = lerpVec3(noticeElbowR, raiseMidElbowR, u);
      pawL = lerpVec3(noticePawL, raiseMidPawL, u);
      pawR = lerpVec3(noticePawR, raiseMidPawR, u);
      pawInward = lerpf(0.28f, 0.74f, u);
      chestShiftY = lerpf(0.010f, 0.016f, u);
      chestShiftZ = lerpf(0.008f, 0.015f, u);
      hugTorsoPitch = lerpf(0.032f, 0.058f, u);
      squash = -0.014f * std::sin(u * kPi);
      hugHeadPitch = lerpf(0.045f, 0.055f, u);
      hugHeadRoll = 0.055f + params.lookYaw * 0.14f;
      sniff = 0.34f * std::sin(params.wiggleTime * 10.5f);
      cheekPuff = 0.14f;
      earL += 0.04f * (1.0f - u * 0.4f);
      earR += 0.04f * (1.0f - u * 0.4f);
      break;
    }

    case HugAffectionPhase::OpenHugPose: {
      const float bounce = -0.012f * std::sin(u * kPi);
      shoulderL = lerpVec3(raiseMidShoulderL, openShoulderL, u);
      shoulderR = lerpVec3(raiseMidShoulderR, openShoulderR, u);
      elbowL = lerpVec3(raiseMidElbowL, openElbowL, u);
      elbowR = lerpVec3(raiseMidElbowR, openElbowR, u);
      pawL = lerpVec3(raiseMidPawL, openPawL, u);
      pawR = lerpVec3(raiseMidPawR, openPawR, u);
      pawInward = lerpf(0.74f, 0.96f, u);
      chestShiftY = lerpf(0.016f, 0.019f, u);
      chestShiftZ = lerpf(0.015f, 0.018f, u);
      hugTorsoPitch = lerpf(0.058f, 0.068f, u);
      squash = bounce;
      hugHeadPitch = 0.055f;
      hugHeadRoll = 0.065f + params.lookYaw * 0.15f;
      sniff = 0.40f * std::sin(params.wiggleTime * 10.0f);
      cheekPuff = 0.15f;
      earL += 0.045f;
      earR += 0.045f;
      break;
    }

    case HugAffectionPhase::AffectionateWiggle: {
      const float wt = params.wiggleTime + params.variation * 1.35f;
      const float waveL = std::sin(wt * 4.8f + std::sin(wt * 1.65f) * 0.65f);
      const float waveR = std::sin(wt * 5.05f + 1.18f + std::cos(wt * 1.45f) * 0.58f);
      const float liftL = std::sin(wt * 6.1f + 0.45f) * 0.015f;
      const float liftR = std::sin(wt * 6.35f + 2.25f) * 0.015f;
      const float fwdL = std::cos(wt * 4.4f) * 0.009f;
      const float fwdR = std::cos(wt * 4.65f + 1.35f) * 0.009f;

      const float gatherWave = std::max(0.0f, std::sin(wt * 1.55f - 0.35f));
      const float gatherIn = std::pow(gatherWave, 2.6f) * 0.036f;

      const float shShiftYL = waveL * 0.006f + liftL * 0.35f;
      const float shShiftYR = waveR * 0.006f + liftR * 0.35f;
      const float bodySway = std::sin(wt * 2.25f) * 0.007f + (waveL - waveR) * 0.002f;
      chestSwayX = bodySway;
      midSwayX = bodySway * 0.55f;
      hugTorsoPitch = 0.062f + 0.012f * std::sin(wt * 2.4f);
      hugTorsoRoll = std::sin(wt * 2.25f) * 0.030f + (waveL - waveR) * 0.010f;

      shoulderL = {
          openShoulderL.x + bodySway + gatherIn * 0.14f,
          openShoulderL.y + shShiftYL,
          openShoulderL.z + fwdL * 0.35f,
      };
      shoulderR = {
          openShoulderR.x + bodySway - gatherIn * 0.14f,
          openShoulderR.y + shShiftYR,
          openShoulderR.z + fwdR * 0.35f,
      };

      elbowL = {
          openElbowL.x + bodySway + waveL * 0.011f + gatherIn * 0.45f,
          openElbowL.y + liftL * 0.55f,
          openElbowL.z + fwdL * 0.55f,
      };
      elbowR = {
          openElbowR.x + bodySway - waveR * 0.011f - gatherIn * 0.45f,
          openElbowR.y + liftR * 0.55f,
          openElbowR.z + fwdR * 0.55f,
      };

      pawL = {
          openPawL.x + bodySway + waveL * 0.017f + gatherIn,
          openPawL.y + liftL,
          openPawL.z + fwdL + gatherIn * 0.25f,
      };
      pawR = {
          openPawR.x + bodySway - waveR * 0.017f - gatherIn,
          openPawR.y + liftR,
          openPawR.z + fwdR + gatherIn * 0.25f,
      };

      pawInward = 0.92f + 0.08f * std::min(1.0f, gatherWave * 1.4f);
      chestShiftY = 0.016f + std::sin(wt * 2.8f) * 0.004f;
      chestShiftZ = 0.018f;
      squash = 0.006f + 0.008f * std::sin(wt * 2.8f);
      hugHeadPitch = 0.05f + 0.020f * std::sin(wt * 2.4f);
      hugHeadRoll = 0.065f * std::sin(wt * 1.85f + 0.4f) + params.lookYaw * 0.16f;
      sniff = 0.48f * std::sin(wt * 10.5f) * (0.65f + 0.35f * std::sin(wt * 2.7f));
      cheekPuff = 0.16f;
      earL += 0.05f * std::sin(wt * 4.4f);
      earR += 0.05f * std::cos(wt * 4.1f);
      break;
    }

    case HugAffectionPhase::HoldPose: {
      const float breathe = std::sin(params.time * 2.8f) * 0.0045f;
      shoulderL = {openShoulderL.x, openShoulderL.y + breathe * 0.5f, openShoulderL.z};
      shoulderR = {openShoulderR.x, openShoulderR.y + breathe * 0.5f, openShoulderR.z};
      elbowL = {openElbowL.x + 0.004f, openElbowL.y + breathe * 0.7f, openElbowL.z};
      elbowR = {openElbowR.x - 0.004f, openElbowR.y + breathe * 0.7f, openElbowR.z};
      pawL = {openPawL.x + 0.004f, openPawL.y + breathe, openPawL.z};
      pawR = {openPawR.x - 0.004f, openPawR.y + breathe, openPawR.z};
      pawInward = 0.90f;
      chestShiftY = 0.015f + breathe * 0.6f;
      chestShiftZ = 0.016f;
      hugTorsoPitch = 0.055f;
      squash = 0.006f * std::sin(params.time * 2.6f);
      hugHeadPitch = 0.045f + 0.012f * std::sin(params.time * 2.2f);
      hugHeadRoll = 0.06f + params.lookYaw * 0.16f;
      sniff = 0.24f * std::sin(params.time * 8.5f);
      cheekPuff = 0.15f;
      earL += 0.04f;
      earR += 0.04f;
      break;
    }

    case HugAffectionPhase::LowerForepaws: {
      const HamsterPose endPose =
          (params.targetPetRegion != PetRegion::ChestBelly &&
           params.targetPetRegion != PetRegion::None)
              ? createPettingPose(params.time, params.lookYaw, params.targetPetRegion)
              : base;
      shoulderL = lerpVec3(openShoulderL, endPose.frontShoulderL, u);
      shoulderR = lerpVec3(openShoulderR, endPose.frontShoulderR, u);
      elbowL = lerpVec3(openElbowL, endPose.frontElbowL, u);
      elbowR = lerpVec3(openElbowR, endPose.frontElbowR, u);
      pawL = lerpVec3(openPawL, endPose.frontPawL, u);
      pawR = lerpVec3(openPawR, endPose.frontPawR, u);
      pawInward = 0.90f * (1.0f - u);
      chestShiftY = 0.015f * (1.0f - u);
      chestShiftZ = 0.016f * (1.0f - u);
      hugTorsoPitch = lerpf(0.055f, endPose.torsoPitch, u);
      hugHeadPitch = lerpf(0.045f, endPose.headPitch, u);
      hugHeadRoll = lerpf(0.06f + params.lookYaw * 0.14f, endPose.headRoll, u);
      cheekPuff = lerpf(0.15f, endPose.cheekPuff, u);
      break;
    }

    case HugAffectionPhase::ReturnToIdle:
    case HugAffectionPhase::None:
    default: {
      cheekPuff = lerpf(0.12f, base.cheekPuff, u);
      break;
    }
  }

  base.squash = squash;
  base.midPos = {base.midPos.x + midSwayX, base.midPos.y, base.midPos.z};
  base.chestPos = {
      base.chestPos.x + chestSwayX,
      base.chestPos.y + chestShiftY,
      base.chestPos.z + chestShiftZ,
  };
  base.headPos = {
      base.headPos.x + chestSwayX * 0.85f,
      base.headPos.y + chestShiftY * 0.85f,
      base.headPos.z + chestShiftZ * 0.65f,
  };
  base.headYaw = params.lookYaw * 0.82f;
  base.headPitch = hugHeadPitch + params.lookPitch * 0.72f;
  base.headRoll = hugHeadRoll + params.lookRoll * 0.70f;
  base.neckYaw = params.neckYaw * 0.70f;
  base.neckPitch = params.neckPitch * 0.65f;
  base.torsoYaw = params.torsoYaw * 0.45f;
  base.torsoPitch = params.torsoPitch * 0.45f + hugTorsoPitch;
  base.torsoRoll = params.torsoRoll * 0.45f + hugTorsoRoll;
  base.cheekPuff = cheekPuff;
  base.sniffBob = sniff;
  base.earTwitchL = earL;
  base.earTwitchR = earR;
  base.frontShoulderL = shoulderL;
  base.frontShoulderR = shoulderR;
  base.frontElbowL = elbowL;
  base.frontElbowR = elbowR;
  base.frontPawL = pawL;
  base.frontPawR = pawR;
  base.frontPawInward = pawInward;
  return base;
}

HamsterPose applySteppedTurnPose(
    const HamsterPose& base,
    float turnStepPhase,
    float turnDir,
    float turnActivity) {
  const float amp = clampf(turnActivity, 0.0f, 1.0f);
  if (amp <= 0.02f) return base;

  const bool isQuad = base.upright < 0.55f;
  const float dir = (turnDir >= 0.0f) ? 1.0f : -1.0f;
  float cycle = std::fmod(turnStepPhase, kTwoPi);
  if (cycle < 0.0f) cycle += kTwoPi;
  const bool isLeftSwing = cycle < kPi;
  const float u = isLeftSwing ? (cycle / kPi) : ((cycle - kPi) / kPi);

  const float thetaStance = dir * kTurnStepArcRad * (0.5f - u) * amp;
  const float thetaSwing = dir * kTurnStepArcRad * (-0.5f + smoothstep01(u)) * amp;

  const float swingBell = std::sin(kPi * u);
  const float liftAmt = (isQuad ? 0.052f : 0.064f) * amp * swingBell;
  const float clearOut = 0.014f * amp * swingBell;
  const float weightDir = isLeftSwing ? 1.0f : -1.0f;
  const float swayX = weightDir * (isQuad ? 0.011f : 0.016f) * amp * swingBell;
  const float bobY = (isQuad ? 0.008f : 0.012f) * amp * swingBell;
  const float rollShift = weightDir * 0.030f * amp * swingBell;

  const float thetaBL = isLeftSwing ? thetaSwing : thetaStance;
  const float thetaBR = isLeftSwing ? thetaStance : thetaSwing;
  const float liftBL = isLeftSwing ? liftAmt : 0.0f;
  const float liftBR = isLeftSwing ? 0.0f : liftAmt;

  const Vec3 rotHindL = rotateXZ(base.hindPawL, thetaBL);
  const Vec3 rotHindR = rotateXZ(base.hindPawR, thetaBR);
  const float minPawY = isQuad ? 0.018f : 0.022f;

  HamsterPose out = base;
  out.hindPawL = {
      rotHindL.x - (isLeftSwing ? clearOut : 0.0f),
      std::max(minPawY, rotHindL.y + liftBL),
      rotHindL.z,
  };
  out.hindPawR = {
      rotHindR.x + (isLeftSwing ? 0.0f : clearOut),
      std::max(minPawY, rotHindR.y + liftBR),
      rotHindR.z,
  };

  if (isQuad) {
    const float thetaFL = isLeftSwing ? thetaSwing : thetaStance;
    const float thetaFR = isLeftSwing ? thetaStance : thetaSwing;
    const float liftFL = isLeftSwing ? liftAmt : 0.0f;
    const float liftFR = isLeftSwing ? 0.0f : liftAmt;

    const Vec3 rotFL = rotateXZ(base.frontPawL, thetaFL);
    const Vec3 rotFR = rotateXZ(base.frontPawR, thetaFR);
    const Vec3 rotElbowL = rotateXZ(base.frontElbowL, thetaFL * 0.62f);
    const Vec3 rotElbowR = rotateXZ(base.frontElbowR, thetaFR * 0.62f);
    const Vec3 rotShoulderL = rotateXZ(base.frontShoulderL, thetaFL * 0.25f);
    const Vec3 rotShoulderR = rotateXZ(base.frontShoulderR, thetaFR * 0.25f);

    out.rumpPos.x -= swayX * 0.55f;
    out.rumpPos.y += bobY * 0.70f;
    out.midPos.x += swayX * 0.45f;
    out.midPos.y += bobY;
    out.chestPos.x += swayX * 0.90f;
    out.chestPos.y += bobY * 0.65f;
    out.headPos.x += swayX * 0.55f;
    out.headPos.y += bobY * 0.45f;
    out.torsoRoll += rollShift * 0.75f;
    out.hindHipL.x -= swayX * 0.35f;
    out.hindHipL.y += bobY * 0.35f;
    out.hindHipR.x -= swayX * 0.35f;
    out.hindHipR.y += bobY * 0.35f;

    out.frontShoulderL = {rotShoulderL.x + swayX * 0.35f, rotShoulderL.y + liftFL * 0.20f, rotShoulderL.z};
    out.frontShoulderR = {rotShoulderR.x + swayX * 0.35f, rotShoulderR.y + liftFR * 0.20f, rotShoulderR.z};
    out.frontElbowL = {
        rotElbowL.x - (isLeftSwing ? clearOut * 0.55f : 0.0f) + swayX * 0.20f,
        std::max(0.036f, rotElbowL.y + liftFL * 0.58f),
        rotElbowL.z,
    };
    out.frontElbowR = {
        rotElbowR.x + (isLeftSwing ? 0.0f : clearOut * 0.55f) + swayX * 0.20f,
        std::max(0.036f, rotElbowR.y + liftFR * 0.58f),
        rotElbowR.z,
    };
    out.frontPawL = {
        rotFL.x - (isLeftSwing ? clearOut : 0.0f),
        std::max(0.018f, rotFL.y + liftFL),
        rotFL.z,
    };
    out.frontPawR = {
        rotFR.x + (isLeftSwing ? 0.0f : clearOut),
        std::max(0.018f, rotFR.y + liftFR),
        rotFR.z,
    };
    return out;
  }

  out.rumpPos.x += swayX;
  out.rumpPos.y += bobY * 0.70f;
  out.midPos.x += swayX * 0.78f;
  out.midPos.y += bobY;
  out.chestPos.x += swayX * 0.55f;
  out.chestPos.y += bobY * 0.75f;
  out.bellyPos.x += swayX * 0.70f;
  out.bellyPos.y += bobY * 0.45f;
  out.headPos.x += swayX * 0.35f;
  out.headPos.y += bobY * 0.55f;
  out.torsoRoll += rollShift;
  out.hindHipL.x += swayX * 0.45f;
  out.hindHipL.y += bobY * 0.35f;
  out.hindHipR.x += swayX * 0.45f;
  out.hindHipR.y += bobY * 0.35f;
  out.frontPawL.x += swayX * 0.45f;
  out.frontPawL.y += bobY * 0.65f;
  out.frontPawL.z += (isLeftSwing ? -0.008f : 0.008f) * swingBell * amp;
  out.frontPawR.x += swayX * 0.45f;
  out.frontPawR.y += bobY * 0.65f;
  out.frontPawR.z += (isLeftSwing ? 0.008f : -0.008f) * swingBell * amp;
  return out;
}

HamsterPose applyQuadrupedGait(
    const HamsterPose& pose,
    float gaitPhase,
    float intensity,
    bool isRunning) {
  if (intensity <= 0.01f) return pose;

  const float amp = std::min(intensity, 1.8f);
  const float scale = std::min(amp, 1.35f);
  const float strideZ = (isRunning ? 0.120f : 0.104f) * scale;
  const float liftY = (isRunning ? 0.034f : 0.028f) * scale;

  const float phaseFL = gaitPhase;
  const float phaseBR = gaitPhase + (isRunning ? 0.30f : 0.22f);
  const float phaseFR = gaitPhase + kPi;
  const float phaseBL = gaitPhase + kPi + (isRunning ? 0.30f : 0.22f);

  auto swingZ = [strideZ](float ph, float forwardBias) {
    return -std::cos(ph) * strideZ + forwardBias;
  };
  auto swingY = [liftY](float ph) {
    return std::max(0.0f, std::sin(ph)) * liftY;
  };

  const float zFL = swingZ(phaseFL, 0.022f);
  const float zFR = swingZ(phaseFR, 0.022f);
  const float yFL = swingY(phaseFL);
  const float yFR = swingY(phaseFR);

  const float bobScale = std::min(amp, 1.2f);
  const float bob = std::abs(std::sin(gaitPhase)) * (isRunning ? 0.018f : 0.011f) * bobScale;
  const float swayX = std::sin(gaitPhase) * (isRunning ? 0.012f : 0.008f) * bobScale;
  const float roll = std::sin(gaitPhase) * (isRunning ? 0.038f : 0.024f);
  const float headCounterPitch = isRunning
      ? (-0.04f + 0.035f * std::sin(gaitPhase * 2.0f))
      : (0.025f * std::sin(gaitPhase * 2.0f));

  HamsterPose out = pose;
  out.rumpPos.x -= swayX * 0.5f;
  out.rumpPos.y += bob * 0.75f;
  out.midPos.x += swayX * 0.4f;
  out.midPos.y += bob * 1.15f;
  out.chestPos.x += swayX;
  out.chestPos.y += bob * 0.65f;
  out.bellyPos.y += bob * 0.35f;

  out.headPos.x += swayX * 0.6f;
  out.headPos.y += bob * 0.45f;
  out.headPos.z += isRunning ? 0.018f : 0.0f;
  out.headPitch += headCounterPitch;
  out.headRoll += roll * 0.45f;

  out.frontShoulderL = {
      pose.frontShoulderL.x + swayX * 0.4f,
      pose.frontShoulderL.y + yFL * 0.22f,
      pose.frontShoulderL.z + zFL * 0.28f,
  };
  out.frontShoulderR = {
      pose.frontShoulderR.x + swayX * 0.4f,
      pose.frontShoulderR.y + yFR * 0.22f,
      pose.frontShoulderR.z + zFR * 0.28f,
  };
  out.frontElbowL = {
      pose.frontElbowL.x + swayX * 0.25f,
      std::max(0.036f, pose.frontElbowL.y + yFL * 0.58f),
      pose.frontElbowL.z + zFL * 0.58f,
  };
  out.frontElbowR = {
      pose.frontElbowR.x + swayX * 0.25f,
      std::max(0.036f, pose.frontElbowR.y + yFR * 0.58f),
      pose.frontElbowR.z + zFR * 0.58f,
  };
  out.frontPawL = {
      pose.frontPawL.x,
      std::max(0.018f, pose.frontPawL.y + yFL),
      pose.frontPawL.z + zFL,
  };
  out.frontPawR = {
      pose.frontPawR.x,
      std::max(0.018f, pose.frontPawR.y + yFR),
      pose.frontPawR.z + zFR,
  };
  out.hindPawL = {
      pose.hindPawL.x,
      std::max(0.018f, pose.hindPawL.y + swingY(phaseBL)),
      pose.hindPawL.z + swingZ(phaseBL, -0.008f),
  };
  out.hindPawR = {
      pose.hindPawR.x,
      std::max(0.018f, pose.hindPawR.y + swingY(phaseBR)),
      pose.hindPawR.z + swingZ(phaseBR, -0.008f),
  };
  return out;
}

HamsterPose applyZoomiesRunGait(
    const HamsterPose& pose,
    float gaitPhase,
    float speedNorm,
    float spineFlex,
    float hopAirFactor) {
  const float spd = clampf(speedNorm, 0.0f, 1.4f);
  const float runScale = std::min(1.0f, spd * 1.15f);

  const float phaseFL = gaitPhase;
  const float phaseFR = gaitPhase + kPi * 0.85f;
  const float phaseBL = gaitPhase + kPi * 1.15f;
  const float phaseBR = gaitPhase + kPi * 1.72f;

  const float strideFront = 0.132f * runScale;
  const float strideHind = 0.138f * runScale;
  const float liftFront = 0.038f * runScale;
  const float liftHind = 0.038f * runScale;

  const float groundMix = 1.0f - hopAirFactor;
  auto swingZ = [groundMix](float ph, float stride, float bias) {
    return (-std::cos(ph) * stride + bias) * groundMix;
  };
  auto swingY = [groundMix](float ph, float lift) {
    return std::max(0.0f, std::sin(ph)) * lift * groundMix;
  };

  const float zFL = swingZ(phaseFL, strideFront, 0.022f);
  const float zFR = swingZ(phaseFR, strideFront, 0.022f);
  const float yFL = swingY(phaseFL, liftFront);
  const float yFR = swingY(phaseFR, liftFront);

  const float spineWave = std::sin(gaitPhase) * 0.016f * spd * groundMix;
  const float backPump = std::abs(std::sin(gaitPhase)) * 0.022f * spd * groundMix + 0.014f * hopAirFactor;
  const float leanRoll = std::sin(gaitPhase) * 0.042f * spd * groundMix;

  const float headCurveX = spineFlex * 0.024f;
  const float chestCurveX = spineFlex * 0.014f;
  const float rumpCurveX = -spineFlex * 0.022f;
  const float tailCurveX = -spineFlex * 0.032f;

  const float tuckY = 0.038f * hopAirFactor;
  const float tuckFrontZ = -0.028f * hopAirFactor;
  const float tuckHindZ = 0.034f * hopAirFactor;

  HamsterPose out = pose;
  out.rumpPos = {
      pose.rumpPos.x + rumpCurveX,
      pose.rumpPos.y + backPump * 0.75f,
      pose.rumpPos.z - spineWave * 0.75f,
  };
  out.midPos = {
      pose.midPos.x + chestCurveX * 0.35f,
      pose.midPos.y + backPump * 1.15f,
      pose.midPos.z + spineWave * 0.25f,
  };
  out.chestPos = {
      pose.chestPos.x + chestCurveX,
      pose.chestPos.y + backPump * 0.65f,
      pose.chestPos.z + spineWave * 0.85f + 0.012f * spd,
  };
  out.bellyPos = {
      pose.bellyPos.x,
      pose.bellyPos.y + backPump * 0.45f,
      pose.bellyPos.z + spineWave * 0.35f,
  };
  out.headPos = {
      pose.headPos.x + headCurveX,
      pose.headPos.y + backPump * 0.45f - 0.010f * spd,
      pose.headPos.z + 0.024f * spd + spineWave * 0.55f,
  };
  out.headPitch += -0.04f * spd + 0.04f * std::sin(gaitPhase * 2.0f) * groundMix;
  out.headRoll += leanRoll * 0.45f;

  out.frontShoulderL = {
      pose.frontShoulderL.x + chestCurveX,
      pose.frontShoulderL.y + yFL * 0.22f,
      pose.frontShoulderL.z + spineWave * 0.6f + zFL * 0.25f,
  };
  out.frontShoulderR = {
      pose.frontShoulderR.x + chestCurveX,
      pose.frontShoulderR.y + yFR * 0.22f,
      pose.frontShoulderR.z + spineWave * 0.6f + zFR * 0.25f,
  };
  out.frontElbowL = {
      pose.frontElbowL.x + chestCurveX * 0.9f,
      std::max(0.036f, pose.frontElbowL.y + yFL * 0.55f + tuckY * 0.6f),
      pose.frontElbowL.z + zFL * 0.55f + tuckFrontZ * 0.6f,
  };
  out.frontElbowR = {
      pose.frontElbowR.x + chestCurveX * 0.9f,
      std::max(0.036f, pose.frontElbowR.y + yFR * 0.55f + tuckY * 0.6f),
      pose.frontElbowR.z + zFR * 0.55f + tuckFrontZ * 0.6f,
  };
  out.frontPawL = {
      pose.frontPawL.x + chestCurveX * 0.8f,
      std::max(0.018f, pose.frontPawL.y + yFL + tuckY),
      pose.frontPawL.z + zFL + tuckFrontZ,
  };
  out.frontPawR = {
      pose.frontPawR.x + chestCurveX * 0.8f,
      std::max(0.018f, pose.frontPawR.y + yFR + tuckY),
      pose.frontPawR.z + zFR + tuckFrontZ,
  };

  out.hindHipL.x += rumpCurveX;
  out.hindHipL.z -= spineWave * 0.6f;
  out.hindHipR.x += rumpCurveX;
  out.hindHipR.z -= spineWave * 0.6f;
  out.hindPawL = {
      pose.hindPawL.x + rumpCurveX * 0.8f,
      std::max(0.018f, pose.hindPawL.y + swingY(phaseBL, liftHind) + tuckY * 1.15f),
      pose.hindPawL.z + swingZ(phaseBL, strideHind, -0.012f) + tuckHindZ,
  };
  out.hindPawR = {
      pose.hindPawR.x + rumpCurveX * 0.8f,
      std::max(0.018f, pose.hindPawR.y + swingY(phaseBR, liftHind) + tuckY * 1.15f),
      pose.hindPawR.z + swingZ(phaseBR, strideHind, -0.012f) + tuckHindZ,
  };

  out.tailPos = {
      pose.tailPos.x + tailCurveX,
      pose.tailPos.y + backPump * 0.75f + 0.008f * std::sin(gaitPhase * 2.0f),
      pose.tailPos.z - spineWave * 0.85f,
  };
  out.tailDir = {
      tailCurveX * 0.4f,
      pose.tailDir.y + 0.012f * spd,
      pose.tailDir.z - 0.008f * spd,
  };
  return out;
}

HamsterPose createInspectingPose(float timeSec, float headYaw) {
  HamsterPose out = createQuadrupedPose();
  const float lean = 0.014f * std::sin(timeSec * 4.5f);
  const float sniff = std::sin(timeSec * 18.5f);
  out.squash = 0.018f + 0.008f * std::sin(timeSec * 6.0f);
  out.midPos.y -= 0.008f;
  out.midPos.z += 0.010f;
  out.chestPos.y -= 0.012f;
  out.chestPos.z += 0.014f;
  out.headPos = {0.0f, 0.164f, 0.186f + lean * 0.5f};
  out.headYaw = headYaw;
  out.headPitch = -0.25f + 0.032f * sniff;
  out.sniffBob = sniff * 0.95f;
  out.earTwitchL = 0.07f * std::sin(timeSec * 8.5f);
  out.earTwitchR = 0.07f * std::cos(timeSec * 7.8f);
  out.frontPawL = {-0.106f, 0.018f, 0.194f};
  out.frontPawR = {0.106f, 0.018f, 0.194f};
  return out;
}

HamsterPose createPickingUpPose(
    float progress,
    const Vec3& seedLocalPos,
    float seedStartRot) {
  const float p = clampf(progress, 0.0f, 1.0f);
  const HamsterPose quad = createQuadrupedPose();
  const HamsterPose upright = createUprightPose();
  const float reachU = clampf(p / 0.38f, 0.0f, 1.0f);
  const float reachEase = reachU * reachU * (3.0f - 2.0f * reachU);
  const float liftU = clampf((p - 0.38f) / 0.62f, 0.0f, 1.0f);
  const float liftEase = liftU * liftU * (3.0f - 2.0f * liftU);

  const HamsterPose crouchPose = lerpPoseAccurate(quad, upright, 0.38f);
  HamsterPose out = (p < 0.38f)
      ? lerpPoseAccurate(quad, crouchPose, reachEase)
      : lerpPoseAccurate(crouchPose, upright, liftEase);

  const Vec3 holdTargetPos{0.0f, 0.396f, 0.228f};
  const float arcOut = std::sin(liftEase * kPi) * 0.028f;
  const Vec3 carrySeedPos = (p < 0.38f)
      ? seedLocalPos
      : Vec3{
            lerpf(seedLocalPos.x, holdTargetPos.x, liftEase),
            lerpf(seedLocalPos.y, holdTargetPos.y, liftEase),
            lerpf(seedLocalPos.z, holdTargetPos.z, liftEase) + arcOut,
        };

  const float gripWidth = (p < 0.38f) ? lerpf(0.095f, 0.068f, reachEase) : lerpf(0.068f, 0.064f, liftEase);
  const float pawY = (p < 0.38f) ? lerpf(0.022f, seedLocalPos.y, reachEase) : (carrySeedPos.y - 0.014f);
  const float pawZ = (p < 0.38f) ? lerpf(0.188f, seedLocalPos.z - 0.004f, reachEase) : (carrySeedPos.z - 0.006f);
  out.headPos = (p < 0.38f)
      ? lerpVec3({0.0f, 0.170f, 0.185f}, {0.0f, 0.355f, 0.115f}, reachEase)
      : lerpVec3({0.0f, 0.355f, 0.115f}, upright.headPos, liftEase);
  out.headPitch = (p < 0.38f) ? lerpf(-0.25f, -0.32f, reachEase) : lerpf(-0.32f, -0.10f, liftEase);
  out.frontPawL = {carrySeedPos.x - gripWidth, pawY, pawZ};
  out.frontPawR = {carrySeedPos.x + gripWidth, pawY, pawZ};
  out.heldSeedAmount = 1.0f;
  out.heldSeedPos = carrySeedPos;
  out.heldSeedSpin = (p < 0.38f) ? seedStartRot : lerpf(seedStartRot, 0.24f, liftEase);
  out.heldSeedTilt = (p < 0.38f) ? 0.14f : lerpf(0.14f, -1.32f, liftEase);
  out.seedBite = 0.0f;
  out.mouthOpen = 0.0f;
  return out;
}

HamsterPose createHoldingPose(float timeSec) {
  HamsterPose out = createUprightPose();
  const float settle = std::sin(timeSec * 5.2f) * 0.005f;
  const float sniff = std::sin(timeSec * 15.0f) * 0.65f;
  const Vec3 seedPos{0.0f, 0.402f + settle, 0.228f};
  out.headPitch = -0.11f + 0.02f * std::sin(timeSec * 6.5f);
  out.sniffBob = sniff;
  out.frontPawL = {-0.064f, seedPos.y - 0.014f, seedPos.z - 0.006f};
  out.frontPawR = {0.064f, seedPos.y - 0.014f, seedPos.z - 0.006f};
  out.heldSeedAmount = 1.0f;
  out.heldSeedPos = seedPos;
  out.heldSeedSpin = 0.24f + 0.07f * std::sin(timeSec * 3.0f);
  out.heldSeedTilt = -1.32f;
  out.seedBite = 0.0f;
  out.mouthOpen = 0.05f;
  return out;
}

HamsterPose createEatingPose(float chewTime, float eatenProgress) {
  HamsterPose out = createUprightPose();
  const float prog = clampf(eatenProgress, 0.0f, 1.0f);
  const float burstEnv = 0.56f + 0.44f * std::sin(chewTime * 2.4f + std::sin(chewTime * 0.85f));
  const float nibble = std::sin(chewTime * 16.5f) * burstEnv;
  const float pawShift = std::sin(chewTime * 4.3f) * 0.009f;
  const float tiltVar = std::sin(chewTime * 2.1f) * 0.055f;

  const float seedBite = clampf(prog / 0.92f, 0.0f, 1.0f);
  const float finalFade = (prog < 0.88f) ? 1.0f : clampf(1.0f - (prog - 0.88f) / 0.12f, 0.0f, 1.0f);
  const float tuckToMouth = (prog < 0.85f) ? 0.0f : ((prog - 0.85f) / 0.15f);

  const Vec3 seedPos{
      0.006f * std::sin(chewTime * 3.1f) * (1.0f - tuckToMouth),
      lerpf(0.412f + 0.036f * prog + 0.006f * nibble, 0.474f, tuckToMouth),
      lerpf(0.222f - 0.010f * prog, 0.205f, tuckToMouth),
  };
  const float pawSpread = lerpf(0.064f, 0.072f, tuckToMouth);

  out.headPitch = -0.13f + 0.042f * nibble;
  out.headYaw = 0.045f * std::sin(chewTime * 1.7f);
  out.headRoll = tiltVar;
  out.cheekPuff = 0.14f +
                  0.27f * std::sin(std::min(1.0f, prog * 1.35f) * kPi * 0.5f) +
                  0.06f * std::sin(chewTime * 10.0f);
  out.chewPhase = chewTime * 7.8f;
  out.sniffBob = nibble * 0.65f;
  out.eyeOpen = 0.90f;
  out.eyeClose = 0.10f;
  out.eyeGazeY = -0.14f;
  out.happyEyes = 0.14f;
  out.frontPawL = {-pawSpread + pawShift * 0.35f, seedPos.y - 0.016f + pawShift, seedPos.z - 0.006f};
  out.frontPawR = {pawSpread + pawShift * 0.35f, seedPos.y - 0.016f - pawShift, seedPos.z - 0.006f};
  out.heldSeedAmount = finalFade;
  out.heldSeedSpin = 0.24f + std::sin(chewTime * 3.1f) * 0.26f + prog * 0.30f;
  out.heldSeedPos = seedPos;
  out.heldSeedTilt = -1.32f + 0.12f * std::sin(chewTime * 2.6f);
  out.seedBite = seedBite;
  out.mouthOpen = burstEnv * (0.42f + 0.58f * std::max(0.0f, std::sin(chewTime * 16.5f)));
  return out;
}

HamsterPose createFinishingPose(float progress, float timeSec) {
  HamsterPose out = createUprightPose();
  const float u = clampf(progress, 0.0f, 1.0f);

  if (u < 0.38f) {
    const float cu = u / 0.38f;
    const float chewEnv = 1.0f - cu;
    const float nibble = std::sin(timeSec * 14.0f) * chewEnv;
    out.headPitch = -0.10f + 0.025f * nibble;
    out.cheekPuff = lerpf(0.38f, 0.18f, cu);
    out.chewPhase = timeSec * 6.5f;
    out.mouthOpen = 0.45f * chewEnv;
    out.frontPawL = {-0.082f, lerpf(0.425f, 0.375f, cu), lerpf(0.220f, 0.210f, cu)};
    out.frontPawR = {0.082f, lerpf(0.425f, 0.375f, cu), lerpf(0.220f, 0.210f, cu)};
    return out;
  }

  if (u < 0.78f) {
    const float gu = (u - 0.38f) / 0.40f;
    const float rubL = std::sin(timeSec * 13.5f);
    const float rubR = std::cos(timeSec * 13.5f);
    out.headPitch = -0.11f + 0.03f * std::sin(timeSec * 6.5f);
    out.headRoll = 0.07f * std::sin(timeSec * 3.5f);
    out.cheekPuff = lerpf(0.18f, 0.10f, gu);
    out.frontPawL = {-0.086f + 0.024f * rubL, 0.468f + 0.034f * rubR, 0.214f};
    out.frontPawR = {0.086f - 0.024f * rubL, 0.468f - 0.034f * rubR, 0.214f};
    return out;
  }

  const float lu = (u - 0.78f) / 0.22f;
  const float ease = lu * lu * (3.0f - 2.0f * lu);
  out.headPitch = lerpf(-0.10f, -0.02f, ease);
  out.cheekPuff = 0.10f;
  out.frontPawL = lerpVec3({-0.090f, 0.455f, 0.214f}, out.frontPawL, ease);
  out.frontPawR = lerpVec3({0.090f, 0.455f, 0.214f}, out.frontPawR, ease);
  return out;
}

HamsterPose createSatisfiedPose(float timeSec) {
  HamsterPose out = createUprightPose();
  out.squash = 0.022f + 0.008f * std::sin(timeSec * 3.2f);
  out.headPitch = -0.02f + 0.015f * std::sin(timeSec * 2.8f);
  out.cheekPuff = 0.10f;
  out.earTwitchL = 0.04f * std::sin(timeSec * 3.5f);
  out.earTwitchR = 0.04f * std::cos(timeSec * 3.1f);
  return out;
}

HamsterPose createKickPose(const KickPoseParams& params) {
  const HamsterPose base = createUprightPose();
  const float s = (params.kickSide >= 0) ? 1.0f : -1.0f;
  const float sup = -s;
  const float u = clampf(params.progress, 0.0f, 1.0f);

  float weightShift = 0.0f;
  float squash = 0.0f;
  float torsoYaw = 0.0f;
  float torsoPitch = 0.0f;
  float torsoRoll = 0.0f;
  float armSpread = 0.0f;
  float kickHipForward = 0.0f;
  Vec3 kickPaw{s * 0.145f, 0.022f, 0.175f};

  if (params.phase == KickPosePhase::Prepare) {
    const float e = smoothstep01(u);
    weightShift = sup * 0.024f * e;
    squash = 0.026f * e;
    torsoRoll = sup * 0.05f * e;
    armSpread = 0.35f * e;
  } else if (params.phase == KickPosePhase::Windup) {
    const float e = smoothstep01(u);
    weightShift = sup * lerpf(0.024f, 0.052f, e);
    squash = lerpf(0.026f, 0.044f, e);
    torsoYaw = s * 0.24f * e;
    torsoPitch = -0.09f * e;
    torsoRoll = sup * lerpf(0.05f, 0.11f, e);
    armSpread = lerpf(0.35f, 1.0f, e);
    kickPaw = {
        s * lerpf(0.145f, 0.165f, e),
        lerpf(0.022f, 0.145f, e),
        lerpf(0.175f, -0.095f, e),
    };
  } else if (params.phase == KickPosePhase::Strike) {
    const float whip = std::pow(u, 1.55f);
    weightShift = sup * lerpf(0.052f, 0.058f, whip);
    squash = lerpf(0.044f, -0.022f, whip);
    torsoYaw = lerpf(s * 0.24f, -s * 0.18f, whip);
    torsoPitch = lerpf(-0.09f, 0.14f, whip);
    torsoRoll = sup * lerpf(0.11f, 0.15f, whip);
    armSpread = lerpf(1.0f, 1.15f, whip);
    kickHipForward = 0.042f * whip;
    kickPaw = {
        s * lerpf(0.165f, 0.085f, whip),
        lerpf(0.145f, 0.095f, whip),
        lerpf(-0.095f, 0.295f, whip),
    };
  } else if (params.phase == KickPosePhase::FollowThrough) {
    if (u < 0.55f) {
      const float f = smoothstep01(u / 0.55f);
      weightShift = sup * lerpf(0.058f, 0.048f, f);
      squash = lerpf(-0.022f, -0.036f, f);
      torsoYaw = -s * lerpf(0.18f, 0.22f, f);
      torsoPitch = lerpf(0.14f, -0.05f, f);
      torsoRoll = sup * lerpf(0.15f, 0.12f, f);
      armSpread = lerpf(1.15f, 0.95f, f);
      kickHipForward = lerpf(0.042f, 0.032f, f);
      kickPaw = {
          s * lerpf(0.085f, 0.035f, f),
          lerpf(0.095f, 0.195f, f),
          lerpf(0.295f, 0.305f, f),
      };
    } else {
      const float r = smoothstep01((u - 0.55f) / 0.45f);
      weightShift = sup * lerpf(0.048f, 0.026f, r);
      squash = lerpf(-0.036f, 0.014f, r);
      torsoYaw = -s * lerpf(0.22f, 0.06f, r);
      torsoPitch = lerpf(-0.05f, 0.02f, r);
      torsoRoll = sup * lerpf(0.12f, 0.05f, r);
      armSpread = lerpf(0.95f, 0.45f, r);
      kickHipForward = lerpf(0.032f, 0.012f, r);
      kickPaw = {
          s * lerpf(0.035f, 0.125f, r),
          lerpf(0.195f, 0.085f, r),
          lerpf(0.305f, 0.220f, r),
      };
    }
  } else {
    const float e = smoothstep01(u);
    weightShift = sup * lerpf(0.026f, 0.0f, e);
    squash = lerpf(0.014f, 0.0f, e);
    torsoYaw = -s * lerpf(0.06f, 0.0f, e);
    torsoPitch = lerpf(0.02f, 0.0f, e);
    torsoRoll = sup * lerpf(0.05f, 0.0f, e);
    armSpread = lerpf(0.45f, 0.0f, e);
    kickHipForward = lerpf(0.012f, 0.0f, e);
    kickPaw = {
        s * lerpf(0.125f, 0.145f, e),
        lerpf(0.085f, 0.022f, e),
        lerpf(0.220f, 0.175f, e),
    };
  }

  const Vec3 supportPaw{sup * 0.145f, 0.022f, 0.175f};
  HamsterPose out = base;
  out.squash = squash;
  out.rumpPos = {base.rumpPos.x + weightShift, base.rumpPos.y - std::max(0.0f, squash) * 0.16f, base.rumpPos.z};
  out.midPos = {base.midPos.x + weightShift * 0.85f, base.midPos.y - std::max(0.0f, squash) * 0.14f, base.midPos.z};
  out.chestPos = {base.chestPos.x + weightShift * 0.55f, base.chestPos.y - std::max(0.0f, squash) * 0.10f, base.chestPos.z};
  out.bellyPos = {base.bellyPos.x + weightShift * 0.72f, base.bellyPos.y - std::max(0.0f, squash) * 0.12f, base.bellyPos.z};
  out.headPos = {base.headPos.x + weightShift * 0.35f, base.headPos.y - std::max(0.0f, squash) * 0.08f, base.headPos.z};
  out.torsoYaw = torsoYaw;
  out.torsoPitch = torsoPitch;
  out.torsoRoll = torsoRoll;
  out.headYaw = params.lookYaw * 0.78f;
  out.headPitch = params.lookPitch * 0.78f;
  out.headRoll = params.lookRoll * 0.65f;
  out.neckYaw = params.neckYaw * 0.75f;
  out.neckPitch = params.neckPitch * 0.75f;
  out.earTwitchL = 0.09f * armSpread + params.earReactL;
  out.earTwitchR = 0.09f * armSpread + params.earReactR;

  const float armCounterZ = torsoYaw * 0.12f;
  out.frontElbowL = {
      base.frontElbowL.x - 0.024f * armSpread + weightShift * 0.4f,
      base.frontElbowL.y + 0.025f * armSpread,
      base.frontElbowL.z,
  };
  out.frontElbowR = {
      base.frontElbowR.x + 0.024f * armSpread + weightShift * 0.4f,
      base.frontElbowR.y + 0.025f * armSpread,
      base.frontElbowR.z,
  };
  out.frontPawL = {
      base.frontPawL.x - 0.048f * armSpread + weightShift * 0.4f,
      base.frontPawL.y + 0.055f * armSpread,
      base.frontPawL.z + 0.022f * armSpread - armCounterZ,
  };
  out.frontPawR = {
      base.frontPawR.x + 0.048f * armSpread + weightShift * 0.4f,
      base.frontPawR.y + 0.055f * armSpread,
      base.frontPawR.z + 0.022f * armSpread + armCounterZ,
  };

  const float hipShiftX = weightShift * 0.45f;
  out.hindHipL = {base.hindHipL.x + hipShiftX, base.hindHipL.y, base.hindHipL.z + (s < 0.0f ? kickHipForward : 0.0f)};
  out.hindHipR = {base.hindHipR.x + hipShiftX, base.hindHipR.y, base.hindHipR.z + (s > 0.0f ? kickHipForward : 0.0f)};
  out.hindPawL = (s < 0.0f) ? kickPaw : supportPaw;
  out.hindPawR = (s > 0.0f) ? kickPaw : supportPaw;
  return out;
}

} // namespace ponpon
