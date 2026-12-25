#pragma once

#include <array>
#include <cstdint>
#include <random>

#include "ponpon_config.hpp"
#include "ponpon_types.hpp"

namespace ponpon {

struct AutonomousDecision {
  HamsterState state = HamsterState::Idle;
  float durationSec = 2.5f;
  bool hasTargetX = false;
  float targetX = 0.0f;
  bool hideRight = false;
};

class AutonomousScheduler {
public:
  void reset(float delaySec = 4.5f);
  void tick(float dt);
  bool isReady() const;
  AutonomousDecision chooseNext(
      float currentX,
      float screenWidth,
      float effScale,
      bool ballActive,
      std::mt19937& rng);

private:
  static constexpr size_t kStateCount = static_cast<size_t>(HamsterState::Count);
  float nextActionTimer_ = 4.5f;
  HamsterState lastChosen_ = HamsterState::Idle;
  std::array<float, kStateCount> cooldowns_{};
};

struct SleepTickResult {
  bool spawnShavings = false;
  bool spawnDigBurst = false;
  bool spawnZ = false;
  bool zAlt = false;
  bool spawnBreath = false;
};

class SleepController {
public:
  float inactivitySec = 0.0f;
  float sleepDurationSec = 0.0f;
  bool manualSleep = false;

  void resetInactivity();
  bool tickAwake(float dt, bool canAutoSleep);
  void enterSleep(bool manual);
  SleepTickResult tickSleeping(float dt);
  void exitSleep();

private:
  float zSpawnTimer_ = 0.0f;
  int zCount_ = 0;
  float breathTimer_ = 2.2f;
  int digBurstsDone_ = 0;
  bool shavingsSpawned_ = false;
};

struct ZoomiesStepOutput {
  ZoomiesPhase phase = ZoomiesPhase::Idle;
  float phaseTime = 0.0f;
  float x = 0.0f;
  float yOffset = 0.0f;
  float vx = 0.0f;
  float yaw = 0.0f;
  float tilt = 0.0f;
  float pitch = 0.0f;
  float squash = 0.0f;
  float upright = 0.0f;
  float headYawLead = 0.0f;
  float headPitchOffset = 0.0f;
  float earPerk = 0.08f;
  float sniffBob = 0.0f;
  float eyeAlertness = 1.0f;
  float hopAirFactor = 0.0f;
  float spineFlex = 0.0f;
  float speedNorm = 0.0f;
  ZoomiesRecoveryStep recoveryStep = ZoomiesRecoveryStep::Steady;
  float exhaleProgress = -1.0f;
  bool emitExhale = false;
  bool emitSparkle = false;
  bool finished = false;
};

class ZoomiesController {
public:
  bool active = false;
  ZoomiesPhase phase = ZoomiesPhase::Idle;
  float phaseTime = 0.0f;
  float phaseDuration = 0.36f;
  float totalTime = 0.0f;
  float totalDuration = 9.5f;

  void start(float x, float yaw, float width, float effScale, std::mt19937& rng);
  void stop();
  ZoomiesStepOutput step(float dt, float width, float effScale, std::mt19937& rng);

private:
  enum class TurnMode : uint8_t { Curve = 0, Edge };
  enum class EdgeSide : uint8_t { None = 0, Left, Right };

  float getMargin(float width, float effScale) const;
  float pickTargetInDirection(int dir, float width, float effScale, std::mt19937& rng) const;
  void enterPhase(ZoomiesPhase next, float duration);
  void beginTurn(int nextDir, TurnMode mode, float width, float effScale, std::mt19937& rng);

  float x_ = 640.0f;
  float vx_ = 0.0f;
  float yaw_ = 0.0f;
  int dir_ = 1;
  int desiredDir_ = 1;
  float targetX_ = 640.0f;

  TurnMode turnMode_ = TurnMode::Curve;
  float turnDuration_ = 0.34f;
  float turnStartYaw_ = 0.0f;
  float turnTargetYaw_ = 0.0f;
  float turnCooldown_ = 0.0f;

  int hopCount_ = 0;
  int burstCount_ = 0;
  EdgeSide lastEdgeTouched_ = EdgeSide::None;
  float surgeMult_ = 1.0f;
  bool exhaleEmitted_ = false;

  float tilt_ = 0.0f;
  float pitch_ = 0.0f;
  float squash_ = 0.0f;
  float upright_ = 0.0f;
  float headYawLead_ = 0.0f;
  float spineFlex_ = 0.0f;
  float yOffset_ = 0.0f;
  float hopAirFactor_ = 0.0f;
};

struct PointerZoneEvaluation {
  PetRegion zone = PetRegion::None;
  float chestScreenX = 0.0f;
  float chestScreenY = 0.0f;
  float chestNormDist = 99.0f;
  bool chestAccessible = false;
  bool isPetting = false;
  bool emitHeart = false;
  bool shouldTriggerHug = false;
  bool isChestBellyRubbing = false;
  bool isNearChestBelly = false;
  bool isWithinHugAnticipationZone = false;
  bool isWithinHugExitZone = false;
};

class InteractionTracker {
public:
  enum class ClickType : uint8_t { Single = 0, Triple };

  float timeSinceCursorActivitySec = 0.0f;
  bool greetedAfterAway = false;

  void tick(float dt);
  void startHugCooldown(float seconds = kHugCooldownSec);
  void lockHugUntilExit();
  void resetHugAccumulators();
  float getChestAwaySec() const { return chestAwaySec_; }
  bool isActivelyPetting() const { return petMotionAccum_ > 20.0f; }
  PetRegion getLastZone() const { return lastZone_; }

  bool notifyCursorActive(); // returns true if shouldGreet
  PointerZoneEvaluation evaluatePointer(
      float px,
      float py,
      bool overPet,
      float petX,
      float petY,
      float petYaw,
      float effScale,
      const HamsterPose& pose,
      float totalTime);

  ClickType registerClick(float nowSec);
  void resetClicks();

private:
  void registerPetMotion(float x, float y, bool& outIsPetting, bool& outEmitHeart);

  static constexpr size_t kMaxClicks = 8;
  std::array<float, kMaxClicks> clickTimestamps_{};
  size_t clickCount_ = 0;

  float petMotionAccum_ = 0.0f;
  float lastPetX_ = 0.0f;
  float lastPetY_ = 0.0f;
  float heartCooldown_ = 0.0f;

  PetRegion lastZone_ = PetRegion::None;
  float lastMoveX_ = 0.0f;
  float lastMoveY_ = 0.0f;
  bool hasLastMove_ = false;
  float lastMoveTimeSec_ = 0.0f;
  float lastMoveDirX_ = 0.0f;
  float lastMoveDirY_ = 0.0f;
  float lastSpeedPx_ = 0.0f;
  float chestRubScore_ = 0.0f;
  float chestApproachScore_ = 0.0f;
  float chestZoneDwellSec_ = 0.0f;
  float chestAwaySec_ = 0.0f;
  float passThroughBlockSec_ = 0.0f;
  float hugCooldownSec_ = 0.0f;
  bool lastNearChestBelly_ = false;
  bool lastInAnticipationZone_ = false;
  bool hugLockUntilExit_ = false;
};

// --- Feeding Manager & Seed Orientation ---

enum class SeedRelativeSector : uint8_t { Front = 0, Side, Behind };

struct SeedRelativeInput {
  float petX = 0.0f;
  float petY = 0.0f;
  float petYaw = 0.0f;
  float petScale = 1.0f;
  float headPosY = 0.558f;
  float seedX = 0.0f;
  float seedY = 0.0f;
  int committedSideMode = 0;  // -1, 0, +1
  int committedSpinSide = 1;  // -1 or +1
  bool turnWasActive = false;
};

struct SeedRelativeResult {
  float dxPx = 0.0f;
  float dyPx = 0.0f;
  float distPx = 0.0f;
  float wx = 0.0f;
  float wy = 0.0f;
  float wz = 0.0f;
  float localX = 0.0f;
  float localZ = 0.0f;
  float bodyAzimuth = 0.0f;
  float absAzimuth = 0.0f;
  float headElevation = 0.0f;
  SeedRelativeSector sector = SeedRelativeSector::Front;
  int sideMode = 0;
  int spinSide = 1;
  bool inDeadzone = false;
  bool needsBodyTurn = false;
  float desiredBodyYaw = 0.0f;
};

SeedRelativeResult computeSeedTargetRelative(const SeedRelativeInput& input);

class FeedingManager {
public:
  static constexpr size_t kMaxSeeds = 12;

  bool hasActiveSeed() const;
  SeedEntity* spawnSeed(float x, float y, float nowSec, float vx, float vy, std::mt19937& rng);
  SeedEntity* getDraggedSeed();
  const SeedEntity* getDraggedSeed() const;
  SeedEntity* getActiveTargetSeed();
  const SeedEntity* getActiveTargetSeed() const;
  SeedEntity* getEatingSeed();
  const SeedEntity* getEatingSeed() const;
  SeedEntity* findFirstActiveLooseSeed(FeedingPhase phase);
  const SeedEntity* findFirstActiveLooseSeed(FeedingPhase phase) const;
  void consumeActiveSeedsIfNeeded(bool consumeIfMostlyEaten, FeedingPhase phase, float petX, float petY, float petYaw, float floorY, float width, float effScale);
  void updatePhysics(float dt, float floorY, float screenWidth, float effScale);
  SeedEntity* startDraggingSeed(uint32_t seedId);
  void moveDraggedSeed(float x, float y);
  void releaseDraggedSeed(float floorY);
  SeedEntity* findSeedAt(float x, float y, float effScale);
  const SeedEntity* findSeedAt(float x, float y, float effScale) const;
  void clearAll();

  static bool isSeedHeldPhase(FeedingPhase phase) {
    return phase == FeedingPhase::PickingUp ||
           phase == FeedingPhase::Holding ||
           phase == FeedingPhase::Eating ||
           phase == FeedingPhase::Finishing;
  }

private:
  std::array<SeedEntity, kMaxSeeds> seeds_{};
  size_t seedCount_ = 0;
  uint32_t nextSeedId_ = 1;
};

// --- Bouncing Rubber Ball Play Controller ---

struct BallPlayOutput {
  BallSessionPhase phase = BallSessionPhase::Idle;
  HamsterState desiredPetState = HamsterState::Idle;
  bool hasMoveTargetX = false;
  float moveTargetX = 0.0f;
  float moveSpeedPx = 0.0f;
  bool isRunning = false;
  bool hasTargetYaw = false;
  float targetYaw = 0.0f;
  float ballHopOffsetY = 0.0f;
  float quadrupedPlayBias = 0.0f;
  float nudgeLean = 0.0f;
  float crouchSquash = 0.0f;
  int pawSwipeSide = 1;
  float pawSwipeAmount = 0.0f;
  float sniffBoost = 0.0f;
  bool emitSparkle = false;
  bool emitHeart = false;
  bool finishedToIdle = false;
};

class BallPlayController {
public:
  BallSessionPhase phase = BallSessionPhase::Idle;
  float phaseTime = 0.0f;
  float sessionElapsedSec = 0.0f;
  float sessionTargetSec = 20.0f;
  float ballIdleSec = 0.0f;
  float userIdleSec = 0.0f;

  bool entryRight = false;
  bool exitRight = true;
  BallPlayBeat playBeat = BallPlayBeat::Observe;
  float playBeatTime = 0.0f;
  float playBeatDuration = 0.8f;

  bool isActive() const { return phase != BallSessionPhase::Idle; }
  bool isCommittedToEdgeExit() const {
    return phase == BallSessionPhase::ChaseEdge ||
           phase == BallSessionPhase::Hide ||
           phase == BallSessionPhase::Return;
  }

  bool startSession(
      float petX,
      float width,
      float floorY,
      float effScale,
      BallEntity& ball,
      std::mt19937& rng);
  void notifyUserInteraction(bool isDragging, const BallEntity& ball);
  void cancelCleanly();

  BallPlayOutput step(
      float dt,
      float petX,
      float width,
      float effScale,
      BallEntity& ball,
      bool suspendedByUser,
      std::mt19937& rng);

private:
  enum class ReturnStep : uint8_t { Walk = 0, Turn, Relax };

  void enterPhase(BallSessionPhase next);
  void startBeat(BallPlayBeat beat, float durationSec, std::mt19937& rng);
  void chooseNextBeat(
      float distToBall,
      float effScale,
      bool waitingForEnd,
      bool wallBlocked,
      std::mt19937& rng);

  bool hasLastBeat_ = false;
  BallPlayBeat lastBeat_ = BallPlayBeat::Observe;
  bool activePushLock_ = false;
  bool pushTriggeredInBeat_ = false;
  bool hopLaunchedInBeat_ = false;
  int pawSwipeSide_ = 1;
  int circleDir_ = 1;
  float hopYOffset_ = 0.0f;
  float hopVy_ = 0.0f;
  float finalPushSniffTime_ = 0.0f;
  float finalPushLungeTime_ = 0.0f;
  float ballExitedElapsed_ = -1.0f;
  ReturnStep returnStep_ = ReturnStep::Walk;
  float returnTargetX_ = 480.0f;
  bool returnRelaxDoneHeart_ = false;
};

// --- Screen-Impact 3D Kick Ball Controller ---

struct KickBallOutput {
  KickBallPhase phase = KickBallPhase::Idle;
  HamsterState desiredPetState = HamsterState::Idle;
  bool hasMoveTargetX = false;
  float moveTargetX = 0.0f;
  float moveSpeedPx = 0.0f;
  bool hasTargetYaw = false;
  float targetYaw = 0.0f;
  int kickSide = 1;
  KickPosePhase kickPosePhase = KickPosePhase::Prepare;
  float kickPoseProgress = 0.0f;
  bool emitSparkle = false;
  float sparkleX = 0.0f;
  float sparkleY = 0.0f;
  bool emitHeart = false;
  BallGlassImpactPulse glassImpactPulse{};
  bool finishedToIdle = false;
};

class KickBallController {
public:
  KickBallPhase phase = KickBallPhase::Idle;
  float phaseTime = 0.0f;
  bool entryRight = false;
  bool exitRight = true;
  int kickSide = 1;
  BallGlassImpactPulse glassImpactPulse{};

  bool isActive() const { return phase != KickBallPhase::Idle; }
  bool isBallPreLaunch() const {
    return phase == KickBallPhase::CornerEnter ||
           phase == KickBallPhase::NoticeAndApproach ||
           phase == KickBallPhase::PrepareStance ||
           phase == KickBallPhase::KickWindup ||
           (phase == KickBallPhase::KickStrike && !contactLaunched_);
  }

  bool startSession(
      float petX,
      float width,
      float height,
      float floorY,
      float effScale,
      BallEntity& ball,
      std::mt19937& rng);
  void cancelCleanly(BallEntity* ball);
  KickBallOutput step(
      float dt,
      float petX,
      float width,
      float height,
      float floorY,
      float effScale,
      BallEntity& ball,
      bool suspendedByUser);

private:
  struct PerspectiveParams {
    float camX = 0.0f;
    float camY = 0.0f;
    float camHeightPx = 0.0f;
    float focalZ = 0.0f;
    float zGlass = 0.0f;
    float rWorld = 0.0f;
  };
  struct BallProjection {
    float screenX = 0.0f;
    float screenY = 0.0f;
    float pScale = 1.0f;
    float projRadiusPx = 22.0f;
    float shadowX = 0.0f;
    float shadowY = 0.0f;
    float shadowRx = 20.0f;
    float shadowRy = 6.0f;
    float shadowAlpha = 0.0f;
    bool inFront = true;
    bool isOutsideScreen = false;
  };

  PerspectiveParams getPerspectiveParams(float width, float height, float floorY, float effScale) const;
  BallProjection projectBall(float width, float height, float floorY, float effScale) const;
  void enterPhase(KickBallPhase next);
  void getSquashComponents(float& outSx, float& outSy, float& outSz) const;
  void syncBallEntity(BallEntity& ball, float width, float height, float floorY, float effScale) const;
  void launchBallFromKick(float width, float height, float floorY, float effScale);
  void triggerScreenGlassRebound(float width, float height, float floorY, float effScale);
  void stepPhysicsSubstep(float subDt, float width, float height, float floorY, float effScale, BallEntity& ball);

  float wx_ = 0.0f;
  float wy_ = 0.0f;
  float wz_ = 0.0f;
  float vx_ = 0.0f;
  float vy_ = 0.0f;
  float vz_ = 0.0f;
  float spinX_ = 0.0f;
  float spinY_ = 0.0f;
  float spinZ_ = 0.0f;
  float rotX_ = 0.0f;
  float rotY_ = 0.0f;
  float rotZ_ = 0.0f;

  bool squashAxisZ_ = true;
  float squashAmt_ = 0.0f;
  float squashVel_ = 0.0f;

  float arrivalDecel_ = 360.0f;
  float arrivalViscDamp_ = 0.16f;
  int arrivalCurveSign_ = -1;
  float arrivalCurveRate_ = 0.0f;
  float arrivalV0_ = 800.0f;

  float settleWx_ = 0.0f;
  float settleWz_ = 34.0f;
  float kickSpotX_ = 0.0f;
  float kickAimYaw_ = 0.0f;
  bool contactLaunched_ = false;
  int bounceCount_ = 0;
  bool impactHeartIssued_ = false;
  bool exitHeartIssued_ = false;
  bool glassImpactTriggered_ = false;
  float rollExitElapsed_ = 0.0f;
  float physicsAccum_ = 0.0f;
  bool sparkleEvent_ = false;
  float sparkleX_ = 0.0f;
  float sparkleY_ = 0.0f;
};

} // namespace ponpon
