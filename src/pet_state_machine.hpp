#pragma once

#include <array>
#include <random>

#include "break_together.hpp"
#include "pet_controllers.hpp"
#include "pet_eyes.hpp"
#include "ponpon_config.hpp"
#include "ponpon_types.hpp"

namespace ponpon {

class PonponStateMachine {
public:
  void initialize(float width, float height, float dpiScale);
  void resize(float width, float height, float dpiScale);

  void setScale(float nextScale);
  void setPosePreference(PosePreference pref);
  PosePreference posePreference() const { return posePref_; }
  void restoreToCenter();

  void setHouseX(float houseX);
  void setHouseBounce(float bounce);
  void setHouseVisible(bool visible);
  bool isHouseVisible() const { return house_.visible; }

  void commandFeedSeed(bool spawnNearHouse = true);
  bool commandPlayBall();
  bool commandKickBall();
  void commandDismissBall();

  void commandNap();
  void commandWake();
  void commandZoomies();
  void commandHideAtEdge();

  void setBreakTogetherState(
      bool active,
      BreakPhase phase,
      bool paused,
      FocusPersonality personality,
      bool enableBreakActivities);
  void triggerBreakReminderNudge();
  void setFirstArrivalState(bool active, FirstArrivalBehaviorMode mode);
  void triggerFirstArrivalNotice();
  bool hasMeaningfulFirstArrivalContact() const { return firstArrivalMeaningfulContact_; }
  void resetForFactoryReset();
  float studyPropAmount() const { return studyPropAmount_; }
  float studyClockGlance() const { return studyClockGlance_; }
  float studyPageFlip() const { return studyPageFlip_; }

  void onPointerMove(float px, float py, bool overPet);
  bool onPointerDown(float px, float py, bool overPet);
  void onPointerUp();
  void onPointerCancel();

  bool hitTestSeed(float px, float py) const;
  bool hitTestBall(float px, float py) const;

  const SceneSnapshot& update(float rawDt);

  HamsterState state() const { return state_; }
  FeedingPhase feedingPhase() const { return feedingPhase_; }
  HugAffectionPhase hugPhase() const { return hugPhase_; }
  bool hasActiveSeed() const { return feeding_.hasActiveSeed(); }
  BallSessionPhase ballSessionPhase() const { return ballPlay_.phase; }
  KickBallPhase kickBallPhase() const { return kickBall_.phase; }
  float totalTime() const { return totalTime_; }
  float scale() const { return scale_; }
  float dpiScale() const { return dpiScale_; }
  float houseX() const { return house_.x; }
  uint32_t committedManualDropSessionId() const { return committedManualDropSessionId_; }
  Vec2 committedManualDropPos() const { return {committedManualDropX_, committedManualDropY_}; }
  const SceneSnapshot& snapshot() const { return snapshot_; }

  bool isDraggingPet() const {
    return state_ == HamsterState::Pickup || state_ == HamsterState::Drag;
  }
  bool isDraggingSeed() const {
    return feeding_.getDraggedSeed() != nullptr;
  }
  bool isDraggingBall() const {
    return ball_.dragging;
  }
  bool isDraggingAny() const {
    return isDraggingPet() || isDraggingSeed() || isDraggingBall();
  }
  bool isBallSessionActive() const {
    return ball_.active || ballPlay_.isActive() || kickBall_.isActive();
  }
  bool isSleepingOrHiding() const {
    return state_ == HamsterState::Sleep || state_ == HamsterState::Hide || state_ == HamsterState::Peek;
  }

private:
  float effScale() const;
  float computeFloorY() const;
  float getQuadrupedReadyFactor() const;
  void advanceGaitPhase(float dt, float speedPx, bool isFast);
  void transitionTo(HamsterState nextState, float durationSec = 3.0f);

  void enterHugPhase(HugAffectionPhase phase, float durationSec);
  void startHugAffection();
  void cancelHugPose(bool applyCooldown = true);
  void runHugStateMachine(float dt);

  void resetSeedTurnTracking();
  SeedRelativeResult stepSeedOrientationTurn(float dt, const SeedEntity& seed, bool allowBodyTurn);
  void enterFeedingPhase(FeedingPhase phase, float durationSec);
  void interruptFeeding(bool consumeIfMostlyEaten);
  void runFeedingStateMachine(float dt, SeedEntity* seed);

  void runBallPlayBehavior(float dt);
  void runKickBallBehavior(float dt);
  void updateBallPhysics(float dt);

  void emitParticle(
      ParticleKind kind,
      float x,
      float y,
      bool hasVelOverride = false,
      float vxOverride = 0.0f,
      float vyOverride = 0.0f,
      bool hasColorOverride = false,
      Vec3 colorOverride = {});
  void updateParticles(float dt);

  void updateStateBehavior(float dt);
  void updatePoseAndOrientation(float dt);
  void syncSnapshot();

  float width_ = 1280.0f;
  float height_ = 720.0f;
  float floorY_ = 692.0f;
  float scale_ = 1.0f;
  float dpiScale_ = 1.0f;
  PosePreference posePref_ = PosePreference::Auto;

  HamsterState state_ = HamsterState::Idle;
  float stateTime_ = 0.0f;
  float stateDuration_ = 3.0f;
  float totalTime_ = 0.0f;

  float x_ = 665.0f;
  float y_ = 692.0f;
  float vx_ = 0.0f;
  float vy_ = 0.0f;
  float yaw_ = 0.0f;
  float targetYaw_ = 0.0f;
  float tilt_ = 0.0f;
  float pitch_ = 0.0f;
  bool visible_ = true;

  HamsterPose pose_ = createUprightPose();
  float gaitPhase_ = 0.0f;

  // Articulated stepped turning state
  float turnGoalYaw_ = 0.0f;
  float turnStepPhase_ = 0.0f;
  float turnActivity_ = 0.0f;
  float lastTurnDir_ = 1.0f;

  // Navigation & hiding
  bool hasMoveTargetX_ = false;
  float moveTargetX_ = 0.0f;
  bool hideRight_ = false;

  // 10-phase feeding state machine
  FeedingPhase feedingPhase_ = FeedingPhase::None;
  float feedingPhaseTime_ = 0.0f;
  float feedingPhaseDuration_ = 0.0f;
  HamsterState preFeedState_ = HamsterState::Idle;
  bool hasPreFeedMoveTargetX_ = false;
  float preFeedMoveTargetX_ = 0.0f;
  float preFeedSleepInactivitySec_ = 0.0f;
  int feedStopDir_ = 1;
  Vec3 pickupSeedLocalPos_{0.0f, 0.066f, 0.32f};
  float pickupSeedStartRot_ = 0.0f;
  float pickupStartX_ = 0.0f;
  bool satisfiedHeartIssued_ = false;
  float seedHandoverProgress_ = 1.0f;
  int seedCommittedSideMode_ = 0;
  int seedSpinSide_ = 1;
  bool seedTurnActive_ = false;
  float seedTurnDwellSec_ = 0.0f;

  // Squash & stretch spring
  float squashVel_ = 0.0f;
  float squashVal_ = 0.0f;

  // Cursor & affectionate hugging state
  float cursorX_ = 0.0f;
  float cursorY_ = 0.0f;
  bool cursorInsidePet_ = false;
  float cursorApproachCooldown_ = 0.0f;
  HugAffectionPhase hugPhase_ = HugAffectionPhase::None;
  float hugPhaseTime_ = 0.0f;
  float hugPhaseDuration_ = 0.0f;
  float hugWiggleTime_ = 0.0f;
  float hugVariationSeed_ = 0.0f;
  float hugRubbingTimer_ = 0.0f;
  bool pendingHugAfterWake_ = false;
  PetRegion petRegion_ = PetRegion::None;

  // Drag physics (pet + ball)
  float dragOffsetX_ = 0.0f;
  float dragOffsetY_ = 0.0f;
  float dragSmoothedVx_ = 0.0f;
  bool activeManualPickup_ = false;
  bool manualPickupDragged_ = false;
  float manualPickupStartX_ = 0.0f;
  float manualPickupStartY_ = 0.0f;
  bool manualDropPendingLand_ = false;
  uint32_t committedManualDropSessionId_ = 0;
  float committedManualDropX_ = 0.0f;
  float committedManualDropY_ = 0.0f;
  float ballDragOffsetX_ = 0.0f;
  float ballDragOffsetY_ = 0.0f;
  float ballDragSmoothedVx_ = 0.0f;
  float ballDragSmoothedVy_ = 0.0f;
  float ballDragMovedPx_ = 0.0f;

  float sleepNestAmount_ = 0.0f;
  float sleepNestHoldTimer_ = 0.0f;

  // Break Together state & Study Buddy prop cues
  bool breakActive_ = false;
  BreakPhase breakPhase_ = BreakPhase::Idle;
  bool breakPaused_ = false;
  FocusPersonality breakPersonality_ = FocusPersonality::Study;
  bool breakActivitiesEnabled_ = true;
  float studyPropAmount_ = 0.0f;
  float studyClockGlance_ = 0.0f;
  float studyPageFlip_ = 0.0f;
  float studyClockCycleTimer_ = 8.5f;
  float studyPageFlipTimer_ = 5.5f;
  float breakActivityTimer_ = 3.5f;

  // First Arrival one-time onboarding state & contact tracking
  bool firstArrivalActive_ = false;
  FirstArrivalBehaviorMode firstArrivalMode_ = FirstArrivalBehaviorMode::None;
  float firstArrivalIdleTimer_ = 1.4f;
  int firstArrivalCycleStep_ = 0;
  float firstArrivalHoverSec_ = 0.0f;
  float firstArrivalContactMovedPx_ = 0.0f;
  float firstArrivalLastPx_ = -1.0f;
  float firstArrivalLastPy_ = -1.0f;
  float firstArrivalLastMoveTime_ = 0.0f;
  bool firstArrivalMeaningfulContact_ = false;

  // Sub-controllers
  AutonomousScheduler autonomous_{};
  FeedingManager feeding_{};
  SleepController sleep_{};
  InteractionTracker interaction_{};
  EyeBehaviorController eyes_{};
  ZoomiesController zoomies_{};
  BallPlayController ballPlay_{};
  KickBallController kickBall_{};
  bool hasZoomiesOut_ = false;
  ZoomiesStepOutput zoomiesOut_{};
  bool hasBallPlayOut_ = false;
  BallPlayOutput ballPlayOut_{};
  bool hasKickBallOut_ = false;
  KickBallOutput kickBallOut_{};

  HouseState house_{};
  BallEntity ball_{};
  std::array<Particle2D, SceneSnapshot::kMaxParticles> particles_{};
  size_t particleCount_ = 0;
  uint32_t nextParticleId_ = 1;

  SceneSnapshot snapshot_{};
  std::mt19937 rng_{0x504F4E50u};
};

} // namespace ponpon
