#pragma once

#include "ponpon_config.hpp"
#include "ponpon_types.hpp"

namespace ponpon {

// Math & angle interpolation helpers matching src/ponpon/animation/transitions.ts
float smoothstep01(float u);
float normalizeAngle(float rad);
float lerpAngle(float a, float b, float t);
float smoothFactor(float speed, float dt);
Vec3 clampGround(const Vec3& v);
HamsterPose lerpPoseAccurate(const HamsterPose& a, const HamsterPose& b, float rawT);

// Core pose builders matching src/ponpon/animation/poses.ts
HamsterPose createSleepPose();

struct DanglePoseOptions {
  HamsterState state = HamsterState::Drag;
  float stateTime = 1.0f;
  float dragVx = 0.0f;
};
HamsterPose createDanglePose(float timeSec, const DanglePoseOptions& options);
HamsterPose createGroomingPose(float timeSec);
HamsterPose createPettingPose(float timeSec, float lookYaw, PetRegion region = PetRegion::Head);

HamsterPose createInspectingPose(float timeSec, float headYaw = 0.0f);
HamsterPose createPickingUpPose(float progress, const Vec3& seedLocalPos, float seedStartRot);
HamsterPose createHoldingPose(float timeSec);
HamsterPose createEatingPose(float chewTime, float eatenProgress = 0.0f);
HamsterPose createFinishingPose(float progress, float timeSec);
HamsterPose createSatisfiedPose(float timeSec);

struct KickPoseParams {
  KickPosePhase phase = KickPosePhase::Recover;
  float progress = 0.0f;
  int kickSide = 1;
  float lookYaw = 0.0f;
  float lookPitch = 0.0f;
  float lookRoll = 0.0f;
  float neckYaw = 0.0f;
  float neckPitch = 0.0f;
  float earReactL = 0.0f;
  float earReactR = 0.0f;
};
HamsterPose createKickPose(const KickPoseParams& params);

struct HugPoseParams {
  HugAffectionPhase phase = HugAffectionPhase::None;
  float progress = 0.0f;
  float time = 0.0f;
  float wiggleTime = 0.0f;
  float variation = 0.0f;
  float lookYaw = 0.0f;
  float lookPitch = 0.0f;
  float lookRoll = 0.0f;
  float neckYaw = 0.0f;
  float neckPitch = 0.0f;
  float torsoYaw = 0.0f;
  float torsoPitch = 0.0f;
  float torsoRoll = 0.0f;
  float earReactL = 0.0f;
  float earReactR = 0.0f;
  PetRegion targetPetRegion = PetRegion::None;
};
HamsterPose createHugAffectionPose(const HugPoseParams& params);

constexpr float kTurnStepArcRad = 0.58f;
HamsterPose applySteppedTurnPose(
    const HamsterPose& base,
    float turnStepPhase,
    float turnDir,
    float turnActivity);

// Locomotion gaits matching src/ponpon/animation/locomotion.ts
HamsterPose applyQuadrupedGait(
    const HamsterPose& pose,
    float gaitPhase,
    float intensity,
    bool isRunning);

HamsterPose applyZoomiesRunGait(
    const HamsterPose& pose,
    float gaitPhase,
    float speedNorm,
    float spineFlex,
    float hopAirFactor);

} // namespace ponpon
