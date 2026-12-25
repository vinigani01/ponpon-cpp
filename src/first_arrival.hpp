#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ponpon_config.hpp"

namespace ponpon {

enum class FirstArrivalStage : uint8_t {
  Arrival1 = 0,
  Arrival2,
  AwaitContact,
  WhoAreYou,
  Hungry1,
  Hungry2,
  FedThanks,
  Done
};

enum class FirstArrivalStatus : uint8_t {
  InProgress = 0,
  Completed
};

struct FirstArrivalRecord {
  int version = 1;
  FirstArrivalStatus status = FirstArrivalStatus::InProgress;
  FirstArrivalStage stage = FirstArrivalStage::Arrival1;
  std::string reason = "fresh-install";
  std::string installId;
  int64_t startedAtMs = 0;
  int64_t updatedAtMs = 0;
  int64_t completedAtMs = 0; // 0 when not yet completed
  bool cursorContactSeen = false;
  bool fedDuringIntro = false;
};

struct FirstArrivalProgressPatch {
  bool hasStage = false;
  FirstArrivalStage stage = FirstArrivalStage::Arrival1;
  bool hasStatus = false;
  FirstArrivalStatus status = FirstArrivalStatus::InProgress;
  bool hasCursorContactSeen = false;
  bool cursorContactSeen = false;
  bool hasFedDuringIntro = false;
  bool fedDuringIntro = false;
  bool hasReason = false;
  std::string reason;
};

struct FirstArrivalBubble {
  std::string id;
  FirstArrivalStage stage = FirstArrivalStage::Done;
  std::wstring text;
};

struct FirstArrivalStepInput {
  float dt = 0.0f;
  bool petVisible = true;
  HamsterState petState = HamsterState::Idle;
  HugAffectionPhase hugPhase = HugAffectionPhase::None;
  FeedingPhase feedingPhase = FeedingPhase::None;
  bool hasActiveSeed = false;
  bool meaningfulCursorContact = false;
  bool bubbleHovered = false;
  bool higherPriorityBubbleActive = false;
};

struct FirstArrivalStepOutput {
  bool active = false;
  FirstArrivalStage stage = FirstArrivalStage::Done;
  FirstArrivalBehaviorMode behaviorMode = FirstArrivalBehaviorMode::None;
  bool hasBubble = false;
  FirstArrivalBubble bubble{};
  bool triggerCuriousNotice = false;
  std::vector<FirstArrivalProgressPatch> progressPatches;
};

const char* firstArrivalStageId(FirstArrivalStage stage);
bool parseFirstArrivalStageId(const std::string& id, FirstArrivalStage& outStage);
const wchar_t* firstArrivalDialogueText(FirstArrivalStage stage);

std::string makeInstallId(int64_t nowMs);
FirstArrivalRecord makeFreshFirstArrivalRecord(int64_t nowMs, const std::string& reason = "fresh-install");
FirstArrivalRecord makeCompletedFirstArrivalRecord(int64_t nowMs, const std::string& reason = "existing-user-migration");

bool applyFirstArrivalPatch(
    FirstArrivalRecord& record,
    const FirstArrivalProgressPatch& patch,
    int64_t nowMs);

std::string serializeFirstArrivalRecord(const FirstArrivalRecord& record);
bool deserializeFirstArrivalRecord(
    const std::string& text,
    int64_t nowMs,
    FirstArrivalRecord& outRecord);

// Platform-independent port of Electron's src/ponpon/firstArrival/controller.ts.
class FirstArrivalController {
 public:
  bool isHydrated() const { return hydrated_; }
  bool isActive() const { return active_; }
  bool isCompleted() const { return completed_; }
  FirstArrivalStage stage() const { return stage_; }

  void hydrate(const FirstArrivalRecord& record);
  std::vector<FirstArrivalProgressPatch> dismissCurrentBubble();
  FirstArrivalStepOutput step(const FirstArrivalStepInput& input);

 private:
  enum class SubPhase : uint8_t {
    Delay = 0,
    Showing,
    Gap
  };

  void queuePatch(const FirstArrivalProgressPatch& patch);
  void enterStage(FirstArrivalStage next, SubPhase initialPhase);
  void complete(const std::string& reason);
  FirstArrivalBehaviorMode computeBehaviorMode() const;
  bool buildCurrentBubble(FirstArrivalBubble& outBubble) const;

  bool hydrated_ = false;
  bool active_ = false;
  bool completed_ = false;
  FirstArrivalStage stage_ = FirstArrivalStage::Done;
  std::string installId_;
  float stageElapsed_ = 0.0f;
  SubPhase phase_ = SubPhase::Delay;
  bool cursorContactSeen_ = false;
  bool fedDuringIntro_ = false;
  bool whoNoticeFired_ = false;
  std::vector<FirstArrivalProgressPatch> pendingPatches_;
};

} // namespace ponpon
