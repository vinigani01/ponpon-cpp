#pragma once

#include <cmath>
#include <cstdint>

namespace ponpon {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// Timing constants (seconds), matching src/ponpon/config.ts
constexpr float kSleepInactivitySec = 75.0f;
constexpr float kGreetAwaySec = 60.0f;
constexpr float kTripleClickWindowSec = 2.0f;
constexpr float kPetHeartCooldownSec = 0.85f;
constexpr float kAutonomousMinIntervalSec = 3.5f;
constexpr float kAutonomousMaxIntervalSec = 9.0f;

// Locomotion speeds (logical px/sec at 100% scale & 96 DPI)
constexpr float kWalkSpeedPx = 115.0f;
constexpr float kRunSpeedPx = 270.0f;
constexpr float kZoomiesSpeedPx = 375.0f;
constexpr float kGravityPx = 1950.0f;

// Edge / hide margins & prop radii (logical px at 100% scale & 96 DPI)
constexpr float kEdgePaddingPx = 72.0f;
constexpr float kHidePeekOffsetPx = 10.0f;
constexpr float kFloorMarginPx = 28.0f;
constexpr float kHouseDepthOffsetY = 26.0f;
constexpr float kHouseDepthScale = 0.88f;
constexpr float kSeedRadiusPx = 17.0f;
constexpr float kBallRadiusPx = 18.0f;

// Target-relative seed tracking & stepped body-turning thresholds
constexpr float kSeedBodyTurnEnterRad = 1.12f;
constexpr float kSeedBodyTurnExitRad = 0.24f;
constexpr float kSeedCenterlineDeadzonePx = 18.0f;
constexpr float kSeedSideEnterPx = 24.0f;
constexpr float kSeedSideExitPx = 10.0f;
constexpr float kSeedTurnDwellSec = 0.14f;
constexpr float kSeedApproachTurnAlignRad = 0.55f;

// Anticipatory hug proximity & hysteresis thresholds (normalized torso-ellipse units & logical px)
constexpr float kHugAnticipationEnterRadius = 1.95f;
constexpr float kHugAnticipationExitRadius = 2.35f;
constexpr float kHugApproachMinScorePx = 12.0f;
constexpr float kHugApproachDwellSec = 0.045f;
constexpr float kHugHoverDwellSec = 0.16f;
constexpr float kHugCooldownSec = 2.0f;

enum class HamsterState : uint8_t {
  Idle = 0,
  Sniff,
  LookAround,
  Walk,
  Turn,
  Run,
  Zoomies,
  Groom,
  Eat,
  Sleep,
  Wake,
  Pet,
  Flinch,
  Pickup,
  Drag,
  Fall,
  Land,
  Hide,
  Peek,
  PlayBall,
  KickBall,
  Greet,
  Count
};

enum class FeedingPhase : uint8_t {
  None = 0,
  SeedSpawned,
  Noticing,
  Approaching,
  Inspecting,
  PickingUp,
  Holding,
  Eating,
  Finishing,
  Satisfied,
  Returning
};

enum class FirstArrivalBehaviorMode : uint8_t {
  None = 0,
  Lost,
  CuriousContact,
  Hungry
};

enum class SeedState : uint8_t {
  Spawning = 0,
  Idle,
  Dragged,
  Targeted,
  Eating,
  Consumed
};

enum class BallSessionPhase : uint8_t {
  Idle = 0,
  BallEntering,
  NoticeBall,
  InspectBall,
  Playing,
  FinalPush,
  BallExiting,
  ChaseEdge,
  Hide,
  Return
};

enum class BallPlayBeat : uint8_t {
  Chase = 0,
  Nudge,
  PawPush,
  Circle,
  Hop,
  Observe,
  Sniff
};

enum class KickBallPhase : uint8_t {
  Idle = 0,
  CornerEnter,
  NoticeAndApproach,
  PrepareStance,
  KickWindup,
  KickStrike,
  KickFollowThrough,
  FlyToScreen,
  ScreenImpact,
  ReboundBounceAndRoll,
  PetRecover
};

enum class KickPosePhase : uint8_t {
  Prepare = 0,
  Windup,
  Strike,
  FollowThrough,
  Recover
};

enum class ParticleKind : uint8_t {
  Heart = 0,
  Sparkle,
  Husk,
  Zzz,
  Shaving,
  Exhale
};

enum class HugAffectionPhase : uint8_t {
  None = 0,
  NoticeAffection,
  RaiseForepaws,
  OpenHugPose,
  AffectionateWiggle,
  HoldPose,
  LowerForepaws,
  ReturnToIdle
};

enum class PetRegion : uint8_t {
  None = 0,
  Head,
  ChestBelly,
  Back,
  Side
};

enum class PosePreference : uint8_t {
  Auto = 0,
  AlwaysUpright
};

enum class BlinkKind : uint8_t {
  Normal = 0,
  SlowSleepy,
  Double,
  Affectionate,
  Startle
};

enum class EmotionMood : uint8_t {
  Calm = 0,
  Curious,
  Relaxed,
  Petted,
  Affectionate,
  Startled,
  Sleepy,
  Sleeping
};

enum class AttentionKind : uint8_t {
  None = 0,
  Cursor,
  Seed,
  Ball,
  Autonomous
};

enum class AttentionStage : uint8_t {
  Idle = 0,
  NoticeTarget,
  EyeTrack,
  HeadTrack,
  NeckAdjust,
  OptionalBodyReorient,
  ReturnToRelaxedPose
};

enum class ZoomiesPhase : uint8_t {
  Idle = 0,
  Excited,
  Accelerating,
  Sprinting,
  Turning,
  Hopping,
  Pausing,
  Decelerating,
  Recovering
};

enum class ZoomiesRecoveryStep : uint8_t {
  Steady = 0,
  Exhale,
  Sniff,
  Groom
};

inline const wchar_t* stateLabelW(HamsterState s) {
  switch (s) {
    case HamsterState::Idle: return L"Idle";
    case HamsterState::Sniff: return L"Sniffing";
    case HamsterState::LookAround: return L"Looking";
    case HamsterState::Walk: return L"Walking";
    case HamsterState::Turn: return L"Turning";
    case HamsterState::Run: return L"Running";
    case HamsterState::Zoomies: return L"Zoomies";
    case HamsterState::Groom: return L"Grooming";
    case HamsterState::Eat: return L"Eating";
    case HamsterState::Sleep: return L"Sleeping";
    case HamsterState::Wake: return L"Waking";
    case HamsterState::Pet: return L"Petted";
    case HamsterState::Flinch: return L"Startled";
    case HamsterState::Pickup: return L"Picked Up";
    case HamsterState::Drag: return L"Held";
    case HamsterState::Fall: return L"Falling";
    case HamsterState::Land: return L"Landed";
    case HamsterState::Hide: return L"Hiding";
    case HamsterState::Peek: return L"Peeking";
    case HamsterState::PlayBall: return L"Playing";
    case HamsterState::KickBall: return L"Kicking Ball";
    case HamsterState::Greet: return L"Greeting";
    default: return L"Idle";
  }
}

} // namespace ponpon
