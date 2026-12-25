#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "ponpon_config.hpp"

namespace ponpon {

struct Vec2 {
  float x = 0.0f;
  float y = 0.0f;
};

struct Vec3 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

inline float clampf(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

inline float lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

inline Vec3 lerpVec3(const Vec3& a, const Vec3& b, float t) {
  return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t)};
}

constexpr float kBasePetHeightPx = 165.0f;
constexpr float kHouseHeightPx = 132.0f;
constexpr float kSeedScalePx = 128.0f;
constexpr float kBallScalePx = 124.0f;
constexpr float kDrawerScalePx = 128.0f;

struct HamsterPose {
  float upright = 0.0f;
  float sleepCurl = 0.0f;
  float dangle = 0.0f;
  float squash = 0.0f;

  Vec3 rumpPos{};
  Vec3 rumpRadius{};
  Vec3 midPos{};
  Vec3 midRadius{};
  Vec3 chestPos{};
  Vec3 chestRadius{};
  Vec3 bellyPos{};
  Vec3 bellyRadius{};

  Vec3 headPos{};
  float headYaw = 0.0f;
  float headPitch = 0.0f;
  float headRoll = 0.0f;
  float neckYaw = 0.0f;
  float neckPitch = 0.0f;
  float torsoYaw = 0.0f;
  float torsoPitch = 0.0f;
  float torsoRoll = 0.0f;
  float cheekPuff = 0.14f;

  float earTwitchL = 0.0f;
  float earTwitchR = 0.0f;

  float eyeClose = 0.0f;
  float eyeOpen = 1.0f;
  float eyeGazeX = 0.0f;
  float eyeGazeY = 0.0f;
  float happyEyes = 0.0f;

  float sniffBob = 0.0f;
  float chewPhase = 0.0f;
  float breathPhase = 0.0f;

  Vec3 frontShoulderL{};
  Vec3 frontShoulderR{};
  Vec3 frontElbowL{};
  Vec3 frontElbowR{};
  Vec3 frontPawL{};
  Vec3 frontPawR{};
  float frontPawInward = 0.0f;

  Vec3 hindHipL{};
  Vec3 hindHipR{};
  Vec3 hindPawL{};
  Vec3 hindPawR{};

  Vec3 tailPos{};
  Vec3 tailDir{};

  float heldSeedAmount = 0.0f;
  float heldSeedSpin = 0.0f;
  Vec3 heldSeedPos{};
  float heldSeedTilt = 0.65f;
  float seedBite = 0.0f;
  float mouthOpen = 0.0f;
};

inline HamsterPose createQuadrupedPose() {
  HamsterPose p{};
  p.upright = 0.0f;
  p.sleepCurl = 0.0f;
  p.dangle = 0.0f;
  p.squash = 0.0f;

  p.rumpPos = {0.0f, 0.205f, -0.195f};
  p.rumpRadius = {0.244f, 0.190f, 0.205f};
  p.midPos = {0.0f, 0.224f, -0.065f};
  p.midRadius = {0.225f, 0.198f, 0.218f};
  p.chestPos = {0.0f, 0.188f, 0.085f};
  p.chestRadius = {0.185f, 0.175f, 0.175f};
  p.bellyPos = {0.0f, 0.098f, -0.035f};
  p.bellyRadius = {0.205f, 0.088f, 0.245f};

  p.headPos = {0.0f, 0.194f, 0.212f};
  p.headPitch = -0.14f;
  p.cheekPuff = 0.14f;
  p.eyeOpen = 1.0f;

  p.frontShoulderL = {-0.128f, 0.082f, 0.118f};
  p.frontShoulderR = {0.128f, 0.082f, 0.118f};
  p.frontElbowL = {-0.136f, 0.050f, 0.155f};
  p.frontElbowR = {0.136f, 0.050f, 0.155f};
  p.frontPawL = {-0.128f, 0.018f, 0.202f};
  p.frontPawR = {0.128f, 0.018f, 0.202f};

  p.hindHipL = {-0.145f, 0.082f, -0.225f};
  p.hindHipR = {0.145f, 0.082f, -0.225f};
  p.hindPawL = {-0.142f, 0.018f, -0.175f};
  p.hindPawR = {0.142f, 0.018f, -0.175f};

  p.tailPos = {0.0f, 0.118f, -0.382f};
  p.tailDir = {0.0f, 0.012f, -0.022f};

  p.heldSeedPos = {0.0f, 0.38f, 0.23f};
  p.heldSeedTilt = 0.65f;
  return p;
}

inline HamsterPose createUprightPose() {
  HamsterPose p{};
  p.upright = 1.0f;

  p.rumpPos = {0.0f, 0.195f, -0.02f};
  p.rumpRadius = {0.282f, 0.195f, 0.248f};
  p.midPos = {0.0f, 0.312f, 0.0f};
  p.midRadius = {0.244f, 0.178f, 0.214f};
  p.chestPos = {0.0f, 0.422f, 0.015f};
  p.chestRadius = {0.204f, 0.142f, 0.184f};
  p.bellyPos = {0.0f, 0.222f, 0.065f};
  p.bellyRadius = {0.252f, 0.184f, 0.200f};

  p.headPos = {0.0f, 0.558f, 0.042f};
  p.cheekPuff = 0.08f;
  p.eyeOpen = 1.0f;

  p.frontShoulderL = {-0.172f, 0.392f, 0.105f};
  p.frontShoulderR = {0.172f, 0.392f, 0.105f};
  p.frontElbowL = {-0.158f, 0.342f, 0.152f};
  p.frontElbowR = {0.158f, 0.342f, 0.152f};
  p.frontPawL = {-0.105f, 0.318f, 0.205f};
  p.frontPawR = {0.105f, 0.318f, 0.205f};

  p.hindHipL = {-0.165f, 0.145f, 0.055f};
  p.hindHipR = {0.165f, 0.145f, 0.055f};
  p.hindPawL = {-0.145f, 0.022f, 0.175f};
  p.hindPawR = {0.145f, 0.022f, 0.175f};

  p.tailPos = {0.0f, 0.095f, -0.245f};
  p.tailDir = {0.0f, 0.016f, -0.032f};

  p.heldSeedPos = {0.0f, 0.38f, 0.23f};
  p.heldSeedTilt = 0.65f;
  return p;
}

inline HamsterPose lerpPose(const HamsterPose& a, const HamsterPose& b, float t) {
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
  out.headYaw = lerpf(a.headYaw, b.headYaw, t);
  out.headPitch = lerpf(a.headPitch, b.headPitch, t);
  out.headRoll = lerpf(a.headRoll, b.headRoll, t);
  out.neckYaw = lerpf(a.neckYaw, b.neckYaw, t);
  out.neckPitch = lerpf(a.neckPitch, b.neckPitch, t);
  out.torsoYaw = lerpf(a.torsoYaw, b.torsoYaw, t);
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
  out.frontPawL = lerpVec3(a.frontPawL, b.frontPawL, t);
  out.frontPawR = lerpVec3(a.frontPawR, b.frontPawR, t);
  out.frontPawInward = lerpf(a.frontPawInward, b.frontPawInward, t);

  out.hindHipL = lerpVec3(a.hindHipL, b.hindHipL, t);
  out.hindHipR = lerpVec3(a.hindHipR, b.hindHipR, t);
  out.hindPawL = lerpVec3(a.hindPawL, b.hindPawL, t);
  out.hindPawR = lerpVec3(a.hindPawR, b.hindPawR, t);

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

struct HouseState {
  float x = 0.0f;
  float y = 0.0f;
  float bounce = 0.0f;
  bool visible = true;
};

struct SeedEntity {
  uint32_t id = 0;
  float x = 0.0f;
  float y = 0.0f;
  float vx = 0.0f;
  float vy = 0.0f;
  bool grounded = false;
  bool dragging = false;
  float rotation = 0.0f;
  float scale = 1.0f;
  float eatenProgress = 0.0f;
  SeedState state = SeedState::Spawning;
  float createdAt = 0.0f;
};

struct BallGlassImpactPulse {
  bool active = false;
  float x = 0.0f;
  float y = 0.0f;
  float radiusPx = 40.0f;
  float age = 0.0f;
  float maxAge = 0.34f;
};

struct BallEntity {
  bool active = false;
  float x = 0.0f;
  float y = 0.0f;
  float vx = 0.0f;
  float vy = 0.0f;
  float rotX = 0.0f;
  float rotZ = 0.0f;
  float radiusPx = kBallRadiusPx;
  bool dragging = false;

  // 3D perspective & physics fields (used by Kick the Ball & smooth rebound)
  float wx = 0.0f;
  float wy = 0.0f;
  float wz = 0.0f;
  float vz = 0.0f;
  float rotY = 0.0f;
  float renderScale = 1.0f;
  float squashX = 1.0f;
  float squashY = 1.0f;
  float squashZ = 1.0f;
  bool hasShadow = false;
  float shadowX = 0.0f;
  float shadowY = 0.0f;
  float shadowRx = 0.0f;
  float shadowRy = 0.0f;
  float shadowAlpha = 0.0f;
  bool inFront = false;
};

struct Particle2D {
  uint32_t id = 0;
  ParticleKind kind = ParticleKind::Heart;
  float x = 0.0f;
  float y = 0.0f;
  float vx = 0.0f;
  float vy = 0.0f;
  float size = 16.0f;
  float alpha = 1.0f;
  float rotation = 0.0f;
  float vr = 0.0f;
  float age = 0.0f;
  float maxAge = 1.5f;
  Vec3 color{0.95f, 0.60f, 0.66f};
};

struct DrawerRenderState {
  bool visible = false;
  float x = 480.0f;
  float y = 692.0f;
  float opacity = 1.0f;
  float open = 0.0f;
  float hover = 0.0f;
  float bounce = 0.0f;
  float tilt = 0.0f;
  float facing = 1.0f;
  float fileCount = 0.0f;
  float paperPop = 0.0f;
};

struct SceneSnapshot {
  float x = 0.0f;
  float y = 0.0f;
  float floorY = 0.0f;
  float scale = 1.0f;
  float dpiScale = 1.0f;
  float yaw = 0.0f; // 0 = front (+Z towards viewer), matching Electron stateMachine.ts
  float tilt = 0.0f;
  float pitch = 0.0f;
  bool visible = true;
  int32_t quality = 2; // Max quality ceiling (0=eco, 1=balanced, 2=high); renderer adapts runtime tier

  HamsterPose pose = createUprightPose();
  HouseState house{};

  FeedingPhase feedingPhase = FeedingPhase::None;
  bool hasLooseSeed = false;
  bool seedInFront = false;
  SeedEntity looseSeed{};

  BallEntity ball{};
  bool ballInFront = false;
  BallSessionPhase ballSessionPhase = BallSessionPhase::Idle;
  KickBallPhase kickBallPhase = KickBallPhase::Idle;
  BallGlassImpactPulse ballGlassImpact{};

  static constexpr size_t kMaxParticles = 48;
  std::array<Particle2D, kMaxParticles> particles{};
  size_t particleCount = 0;

  float sleepNestAmount = 0.0f;
  DrawerRenderState drawer{};
};

// Exact 16-byte-aligned cbuffer matching shaders/ponpon.hlsl (38 x 16 = 608 bytes)
struct alignas(16) PonponShaderConstants {
  // Slot 0
  Vec2 uResolution;
  float uTime = 0.0f;
  int32_t uQuality = 2;

  // Slot 1
  float uOrbitMode = 0.0f;
  float uCamYaw = 0.0f;
  float uCamPitch = 0.14f;
  float uCamDist = 2.6f;

  // Slot 2
  Vec2 uPetScreenPos;
  float uPetScalePx = 165.0f;
  float uPetYaw = 0.0f;

  // Slot 3
  float uPetTilt = 0.0f;
  float uPetPitch = 0.0f;
  float uVisible = 1.0f;
  float uUpright = 0.0f;

  // Slot 4
  float uSleepCurl = 0.0f;
  float uDangle = 0.0f;
  float uSquash = 0.0f;
  float uCheekPuff = 0.14f;

  // Slot 5
  Vec3 uRumpPos;
  float uEarTwitchL = 0.0f;

  // Slot 6
  Vec3 uRumpRad;
  float uEarTwitchR = 0.0f;

  // Slot 7
  Vec3 uMidPos;
  float uEyeClose = 0.0f;

  // Slot 8
  Vec3 uMidRad;
  float uEyeOpen = 1.0f;

  // Slot 9
  Vec3 uChestPos;
  float uHappyEyes = 0.0f;

  // Slot 10
  Vec3 uChestRad;
  float uSniffBob = 0.0f;

  // Slot 11
  Vec3 uBellyPos;
  float uChewPhase = 0.0f;

  // Slot 12
  Vec3 uBellyRad;
  float uBreathPhase = 0.0f;

  // Slot 13
  Vec3 uHeadPos;
  float uPawInward = 0.0f;

  // Slot 14
  Vec3 uHeadRot; // x=pitch, y=yaw, z=roll
  float uHeldSeedAmount = 0.0f;

  // Slot 15
  Vec3 uTorsoRot; // x=pitch, y=yaw, z=roll
  float uHeldSeedSpin = 0.0f;

  // Slot 16
  Vec2 uNeckRot; // x=pitch, y=yaw
  Vec2 uEyeGaze;

  // Slot 17
  Vec3 uShoulderL;
  float uHeldSeedTilt = 0.0f;

  // Slot 18
  Vec3 uShoulderR;
  float uSeedBite = 0.0f;

  // Slot 19
  Vec3 uElbowL;
  float uMouthOpen = 0.0f;

  // Slot 20
  Vec3 uElbowR;
  float uHouseScalePx = 132.0f;

  // Slot 21
  Vec3 uPawFL;
  float uHouseBounce = 0.0f;

  // Slot 22
  Vec3 uPawFR;
  float uHouseVisible = 1.0f;

  // Slot 23
  Vec3 uHipL;
  float uSeedScalePx = 128.0f;

  // Slot 24
  Vec3 uHipR;
  float uSeedRot = 0.0f;

  // Slot 25
  Vec3 uPawBL;
  float uSeedVisible = 0.0f;

  // Slot 26
  Vec3 uPawBR;
  float uSeedInFront = 0.0f;

  // Slot 27
  Vec3 uTailPos;
  float uBallScalePx = 124.0f;

  // Slot 28
  Vec3 uTailDir;
  float uBallRotY = 0.0f;

  // Slot 29
  Vec3 uHeldSeedPos;
  float uBallShadowAlpha = 0.0f;

  // Slot 30
  Vec2 uHouseScreenPos;
  Vec2 uSeedScreenPos;

  // Slot 31
  Vec2 uBallScreenPos;
  Vec2 uBallRot;

  // Slot 32
  Vec3 uBallSquash{1.0f, 1.0f, 1.0f};
  float uBallVisible = 0.0f;

  // Slot 33
  Vec2 uBallShadowPos;
  Vec2 uBallShadowRad{10.0f, 10.0f};

  // Slot 34
  float uBallInFront = 0.0f;
  float uDrawerScalePx = 128.0f;
  Vec2 uDrawerScreenPos;

  // Slot 35
  float uDrawerVisible = 0.0f;
  float uDrawerOpacity = 0.0f;
  float uDrawerOpen = 0.0f;
  float uDrawerHover = 0.0f;

  // Slot 36
  float uDrawerBounce = 0.0f;
  float uDrawerTilt = 0.0f;
  float uDrawerFacing = 1.0f;
  float uDrawerFiles = 0.0f;

  // Slot 37
  float uDrawerPaperPop = 0.0f;
  Vec3 _padTail;
};

// Dedicated lightweight cbuffer (b1) for floating particles & glass impact ripple (3 x 16 = 48 bytes)
struct alignas(16) ParticleShaderConstants {
  Vec2 uPartPos;
  float uPartSize = 16.0f;
  float uPartRot = 0.0f;

  Vec3 uPartColor{0.95f, 0.60f, 0.66f};
  float uPartAlpha = 1.0f;

  float uPartKind = 0.0f;    // 0=heart, 1=sparkle, 2=husk, 3=zzz, 4=shaving, 5=exhale, 6=glassImpact, 7=nestShadow
  float uPartProgress = 0.0f; // age / maxAge
  float uPartVariant = 0.0f;
  float uPartDpi = 1.0f;
};

static_assert(sizeof(PonponShaderConstants) == 38 * 16,
              "PonponShaderConstants must exactly match 38 float4 HLSL cbuffer slots");
static_assert(sizeof(ParticleShaderConstants) == 3 * 16,
              "ParticleShaderConstants must match 3 float4 HLSL cbuffer slots");

} // namespace ponpon
