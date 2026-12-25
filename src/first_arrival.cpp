#include "first_arrival.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <sstream>

namespace ponpon {
namespace {

constexpr float kInitialPauseSec = 1.6f;
constexpr float kResumePauseSec = 0.75f;
constexpr float kLineArrival1Sec = 3.4f;
constexpr float kGapAfterArrival1Sec = 0.9f;
constexpr float kLineArrival2Sec = 3.5f;
constexpr float kGapAfterArrival2Sec = 0.85f;
constexpr float kAwaitContactTimeoutSec = 16.0f;
constexpr float kWhoDelaySec = 0.28f;
constexpr float kLineWhoSec = 3.6f;
constexpr float kGapAfterWhoSec = 1.05f;
constexpr float kLineHungry1Sec = 3.4f;
constexpr float kGapAfterHungry1Sec = 0.95f;
constexpr float kLineHungry2Sec = 5.2f;
constexpr float kFedThanksDurationSec = 3.6f;

std::atomic<uint32_t> g_installCounter{1};

std::string trimCopy(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) {
    ++a;
  }
  size_t b = s.size();
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) {
    --b;
  }
  return s.substr(a, b - a);
}

int stageOrder(FirstArrivalStage s) {
  return static_cast<int>(s);
}

bool parseInt64(const std::string& s, int64_t& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  const long long v = std::strtoll(s.c_str(), &end, 10);
  if (!end || *end != '\0') return false;
  out = static_cast<int64_t>(v);
  return true;
}

std::string sanitizeReason(const std::string& raw, const std::string& fallback) {
  std::string out;
  out.reserve(raw.size());
  for (char ch : raw) {
    if (ch == '\r' || ch == '\n' || ch == '=') continue;
    out.push_back(ch);
  }
  out = trimCopy(out);
  return out.empty() ? fallback : out;
}

} // namespace

const char* firstArrivalStageId(FirstArrivalStage stage) {
  switch (stage) {
    case FirstArrivalStage::Arrival1: return "arrival_1";
    case FirstArrivalStage::Arrival2: return "arrival_2";
    case FirstArrivalStage::AwaitContact: return "await_contact";
    case FirstArrivalStage::WhoAreYou: return "who_are_you";
    case FirstArrivalStage::Hungry1: return "hungry_1";
    case FirstArrivalStage::Hungry2: return "hungry_2";
    case FirstArrivalStage::FedThanks: return "fed_thanks";
    case FirstArrivalStage::Done: return "done";
  }
  return "done";
}

bool parseFirstArrivalStageId(const std::string& id, FirstArrivalStage& outStage) {
  if (id == "arrival_1") { outStage = FirstArrivalStage::Arrival1; return true; }
  if (id == "arrival_2") { outStage = FirstArrivalStage::Arrival2; return true; }
  if (id == "await_contact") { outStage = FirstArrivalStage::AwaitContact; return true; }
  if (id == "who_are_you") { outStage = FirstArrivalStage::WhoAreYou; return true; }
  if (id == "hungry_1") { outStage = FirstArrivalStage::Hungry1; return true; }
  if (id == "hungry_2") { outStage = FirstArrivalStage::Hungry2; return true; }
  if (id == "fed_thanks") { outStage = FirstArrivalStage::FedThanks; return true; }
  if (id == "done") { outStage = FirstArrivalStage::Done; return true; }
  return false;
}

const wchar_t* firstArrivalDialogueText(FirstArrivalStage stage) {
  switch (stage) {
    case FirstArrivalStage::Arrival1: return L"Where am I?";
    case FirstArrivalStage::Arrival2: return L"Did I get lost?";
    case FirstArrivalStage::WhoAreYou: return L"Who are you?";
    case FirstArrivalStage::Hungry1: return L"I'm so hungry...";
    case FirstArrivalStage::Hungry2: return L"Can you give me a seed?";
    case FirstArrivalStage::FedThanks: return L"Ooh, a seed! Thank you!";
    case FirstArrivalStage::AwaitContact:
    case FirstArrivalStage::Done:
    default:
      return L"";
  }
}

std::string makeInstallId(int64_t nowMs) {
  const uint32_t seq = g_installCounter.fetch_add(1, std::memory_order_relaxed);
  char buf[64] = {};
  std::snprintf(buf, sizeof(buf), "native_%lld_%u", static_cast<long long>(nowMs), seq);
  return std::string(buf);
}

FirstArrivalRecord makeFreshFirstArrivalRecord(int64_t nowMs, const std::string& reason) {
  FirstArrivalRecord rec{};
  rec.version = 1;
  rec.status = FirstArrivalStatus::InProgress;
  rec.stage = FirstArrivalStage::Arrival1;
  rec.reason = sanitizeReason(reason, "fresh-install");
  rec.installId = makeInstallId(nowMs);
  rec.startedAtMs = nowMs;
  rec.updatedAtMs = nowMs;
  rec.completedAtMs = 0;
  rec.cursorContactSeen = false;
  rec.fedDuringIntro = false;
  return rec;
}

FirstArrivalRecord makeCompletedFirstArrivalRecord(int64_t nowMs, const std::string& reason) {
  FirstArrivalRecord rec{};
  rec.version = 1;
  rec.status = FirstArrivalStatus::Completed;
  rec.stage = FirstArrivalStage::Done;
  rec.reason = sanitizeReason(reason, "existing-user-migration");
  rec.installId = makeInstallId(nowMs);
  rec.startedAtMs = nowMs;
  rec.updatedAtMs = nowMs;
  rec.completedAtMs = nowMs;
  rec.cursorContactSeen = false;
  rec.fedDuringIntro = false;
  return rec;
}

bool applyFirstArrivalPatch(
    FirstArrivalRecord& record,
    const FirstArrivalProgressPatch& patch,
    int64_t nowMs) {
  if (record.status == FirstArrivalStatus::Completed) return false;
  bool changed = false;

  if (patch.hasCursorContactSeen && patch.cursorContactSeen && !record.cursorContactSeen) {
    record.cursorContactSeen = true;
    changed = true;
  }
  if (patch.hasFedDuringIntro && patch.fedDuringIntro && !record.fedDuringIntro) {
    record.fedDuringIntro = true;
    changed = true;
  }
  if (patch.hasStage && stageOrder(patch.stage) > stageOrder(record.stage)) {
    record.stage = patch.stage;
    changed = true;
  }
  if ((patch.hasStatus && patch.status == FirstArrivalStatus::Completed) ||
      record.stage == FirstArrivalStage::Done) {
    record.status = FirstArrivalStatus::Completed;
    record.stage = FirstArrivalStage::Done;
    if (record.completedAtMs <= 0) {
      record.completedAtMs = nowMs;
    }
    if (patch.hasReason && !patch.reason.empty()) {
      record.reason = sanitizeReason(patch.reason, record.reason);
    }
    changed = true;
  }
  if (changed) {
    record.updatedAtMs = nowMs;
  }
  return changed;
}

std::string serializeFirstArrivalRecord(const FirstArrivalRecord& record) {
  std::ostringstream oss;
  oss << "version=" << record.version << "\n";
  oss << "status=" << (record.status == FirstArrivalStatus::Completed ? "completed" : "in_progress") << "\n";
  oss << "stage=" << firstArrivalStageId(record.stage) << "\n";
  oss << "reason=" << sanitizeReason(record.reason, "fresh-install") << "\n";
  oss << "installId=" << sanitizeReason(record.installId, "native_default") << "\n";
  oss << "startedAtMs=" << record.startedAtMs << "\n";
  oss << "updatedAtMs=" << record.updatedAtMs << "\n";
  oss << "completedAtMs=" << record.completedAtMs << "\n";
  oss << "cursorContactSeen=" << (record.cursorContactSeen ? 1 : 0) << "\n";
  oss << "fedDuringIntro=" << (record.fedDuringIntro ? 1 : 0) << "\n";
  return oss.str();
}

bool deserializeFirstArrivalRecord(
    const std::string& text,
    int64_t nowMs,
    FirstArrivalRecord& outRecord) {
  std::istringstream iss(text);
  std::string line;
  bool sawStatus = false;
  FirstArrivalRecord rec{};
  rec.startedAtMs = nowMs;
  rec.updatedAtMs = nowMs;

  while (std::getline(iss, line)) {
    const std::string t = trimCopy(line);
    if (t.empty() || t[0] == '#') continue;
    const size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = trimCopy(t.substr(0, eq));
    const std::string val = trimCopy(t.substr(eq + 1));

    if (key == "version") {
      int64_t v = 1;
      if (parseInt64(val, v) && v >= 1) rec.version = static_cast<int>(v);
    } else if (key == "status") {
      if (val == "completed") {
        rec.status = FirstArrivalStatus::Completed;
        sawStatus = true;
      } else if (val == "in_progress") {
        rec.status = FirstArrivalStatus::InProgress;
        sawStatus = true;
      } else {
        return false;
      }
    } else if (key == "stage") {
      FirstArrivalStage parsedStage = FirstArrivalStage::Arrival1;
      if (parseFirstArrivalStageId(val, parsedStage)) {
        rec.stage = parsedStage;
      }
    } else if (key == "reason") {
      rec.reason = sanitizeReason(val, "fresh-install");
    } else if (key == "installId") {
      rec.installId = sanitizeReason(val, "");
    } else if (key == "startedAtMs") {
      int64_t v = 0;
      if (parseInt64(val, v) && v >= 0) rec.startedAtMs = v;
    } else if (key == "updatedAtMs") {
      int64_t v = 0;
      if (parseInt64(val, v) && v >= 0) rec.updatedAtMs = v;
    } else if (key == "completedAtMs") {
      int64_t v = 0;
      if (parseInt64(val, v) && v >= 0) rec.completedAtMs = v;
    } else if (key == "cursorContactSeen") {
      rec.cursorContactSeen = (val == "1" || val == "true");
    } else if (key == "fedDuringIntro") {
      rec.fedDuringIntro = (val == "1" || val == "true");
    }
  }

  if (!sawStatus) return false;
  if (rec.installId.empty()) rec.installId = makeInstallId(nowMs);
  if (rec.reason.empty()) rec.reason = "fresh-install";

  if (rec.status == FirstArrivalStatus::Completed || rec.stage == FirstArrivalStage::Done) {
    rec.status = FirstArrivalStatus::Completed;
    rec.stage = FirstArrivalStage::Done;
    if (rec.completedAtMs <= 0) rec.completedAtMs = nowMs;
  } else {
    rec.completedAtMs = 0;
  }

  outRecord = std::move(rec);
  return true;
}

void FirstArrivalController::hydrate(const FirstArrivalRecord& record) {
  hydrated_ = true;
  pendingPatches_.clear();
  whoNoticeFired_ = false;

  if (record.status == FirstArrivalStatus::Completed || record.stage == FirstArrivalStage::Done) {
    active_ = false;
    completed_ = true;
    stage_ = FirstArrivalStage::Done;
    installId_ = record.installId;
    stageElapsed_ = 0.0f;
    phase_ = SubPhase::Delay;
    cursorContactSeen_ = record.cursorContactSeen;
    fedDuringIntro_ = record.fedDuringIntro;
    return;
  }

  active_ = true;
  completed_ = false;
  installId_ = record.installId;
  cursorContactSeen_ = record.cursorContactSeen;
  fedDuringIntro_ = record.fedDuringIntro;
  stage_ = record.stage;
  stageElapsed_ = 0.0f;

  if (stage_ == FirstArrivalStage::AwaitContact || stage_ == FirstArrivalStage::FedThanks) {
    phase_ = SubPhase::Showing;
  } else {
    // Arrival1 initial settle or mid-sequence crash resume settle
    phase_ = SubPhase::Delay;
  }
}

void FirstArrivalController::queuePatch(const FirstArrivalProgressPatch& patch) {
  pendingPatches_.push_back(patch);
}

void FirstArrivalController::enterStage(FirstArrivalStage next, SubPhase initialPhase) {
  stage_ = next;
  phase_ = initialPhase;
  stageElapsed_ = 0.0f;
  FirstArrivalProgressPatch p{};
  p.hasStage = true;
  p.stage = next;
  queuePatch(p);
}

void FirstArrivalController::complete(const std::string& reason) {
  active_ = false;
  completed_ = true;
  stage_ = FirstArrivalStage::Done;
  FirstArrivalProgressPatch p{};
  p.hasStage = true;
  p.stage = FirstArrivalStage::Done;
  p.hasStatus = true;
  p.status = FirstArrivalStatus::Completed;
  p.hasReason = true;
  p.reason = reason;
  p.hasCursorContactSeen = true;
  p.cursorContactSeen = cursorContactSeen_;
  p.hasFedDuringIntro = true;
  p.fedDuringIntro = fedDuringIntro_;
  queuePatch(p);
}

std::vector<FirstArrivalProgressPatch> FirstArrivalController::dismissCurrentBubble() {
  if (!active_ || phase_ != SubPhase::Showing) {
    return {};
  }

  switch (stage_) {
    case FirstArrivalStage::Arrival1:
      enterStage(FirstArrivalStage::Arrival2, SubPhase::Delay);
      stageElapsed_ = kResumePauseSec - 0.3f;
      break;
    case FirstArrivalStage::Arrival2:
      if (cursorContactSeen_) {
        enterStage(FirstArrivalStage::WhoAreYou, SubPhase::Delay);
      } else {
        enterStage(FirstArrivalStage::AwaitContact, SubPhase::Showing);
      }
      break;
    case FirstArrivalStage::WhoAreYou:
      enterStage(FirstArrivalStage::Hungry1, SubPhase::Delay);
      break;
    case FirstArrivalStage::Hungry1:
      enterStage(FirstArrivalStage::Hungry2, SubPhase::Delay);
      break;
    case FirstArrivalStage::Hungry2:
      complete("completed-sequence");
      break;
    case FirstArrivalStage::FedThanks:
      complete("completed-with-seed");
      break;
    default:
      break;
  }

  auto out = std::move(pendingPatches_);
  pendingPatches_.clear();
  return out;
}

FirstArrivalBehaviorMode FirstArrivalController::computeBehaviorMode() const {
  if (!active_) return FirstArrivalBehaviorMode::None;
  if (stage_ == FirstArrivalStage::WhoAreYou) return FirstArrivalBehaviorMode::CuriousContact;
  if (stage_ == FirstArrivalStage::Hungry1 || stage_ == FirstArrivalStage::Hungry2) {
    return FirstArrivalBehaviorMode::Hungry;
  }
  if (stage_ == FirstArrivalStage::FedThanks) return FirstArrivalBehaviorMode::None;
  return FirstArrivalBehaviorMode::Lost;
}

bool FirstArrivalController::buildCurrentBubble(FirstArrivalBubble& outBubble) const {
  if (!active_ || phase_ != SubPhase::Showing) return false;
  switch (stage_) {
    case FirstArrivalStage::Arrival1:
    case FirstArrivalStage::Arrival2:
    case FirstArrivalStage::WhoAreYou:
    case FirstArrivalStage::Hungry1:
    case FirstArrivalStage::Hungry2:
    case FirstArrivalStage::FedThanks:
      outBubble.id = installId_ + ":" + firstArrivalStageId(stage_);
      outBubble.stage = stage_;
      outBubble.text = firstArrivalDialogueText(stage_);
      return true;
    case FirstArrivalStage::AwaitContact:
    case FirstArrivalStage::Done:
    default:
      return false;
  }
}

FirstArrivalStepOutput FirstArrivalController::step(const FirstArrivalStepInput& input) {
  FirstArrivalStepOutput out{};
  if (!hydrated_ || !active_ || completed_) {
    out.active = false;
    out.stage = stage_;
    out.behaviorMode = FirstArrivalBehaviorMode::None;
    return out;
  }

  const float dt = std::clamp(input.dt, 0.0f, 0.1f);
  bool triggerCuriousNotice = false;

  // 1. Track meaningful cursor contact (one-time)
  if (input.meaningfulCursorContact && !cursorContactSeen_) {
    cursorContactSeen_ = true;
    FirstArrivalProgressPatch p{};
    p.hasCursorContactSeen = true;
    p.cursorContactSeen = true;
    queuePatch(p);
    if (stage_ == FirstArrivalStage::Arrival1 ||
        stage_ == FirstArrivalStage::Arrival2 ||
        stage_ == FirstArrivalStage::AwaitContact) {
      triggerCuriousNotice = true;
    }
  }

  // 2. Track user feeding Ponpon at any point during the intro
  const bool seedDetected = input.hasActiveSeed || input.feedingPhase != FeedingPhase::None;
  if (seedDetected && !fedDuringIntro_) {
    fedDuringIntro_ = true;
    FirstArrivalProgressPatch p{};
    p.hasFedDuringIntro = true;
    p.fedDuringIntro = true;
    queuePatch(p);
    if (stage_ != FirstArrivalStage::FedThanks) {
      enterStage(FirstArrivalStage::FedThanks, SubPhase::Delay);
    }
  }

  const bool userBusy =
      input.hugPhase != HugAffectionPhase::None ||
      input.petState == HamsterState::Pickup ||
      input.petState == HamsterState::Drag ||
      input.petState == HamsterState::Fall ||
      input.petState == HamsterState::Pet ||
      input.petState == HamsterState::Zoomies ||
      (input.petState == HamsterState::Eat && stage_ != FirstArrivalStage::FedThanks);

  const bool blockedByVisibilityOrPriority = !input.petVisible || input.higherPriorityBubbleActive;
  const bool pauseReadingTimer = (phase_ == SubPhase::Showing) && input.bubbleHovered;

  if (!blockedByVisibilityOrPriority && (!userBusy || stage_ == FirstArrivalStage::FedThanks) && !pauseReadingTimer) {
    stageElapsed_ += dt;
  }

  // 3. Stage progression
  if (!blockedByVisibilityOrPriority) {
    switch (stage_) {
      case FirstArrivalStage::Arrival1:
        if (phase_ == SubPhase::Delay && stageElapsed_ >= kInitialPauseSec) {
          phase_ = SubPhase::Showing;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kLineArrival1Sec) {
          phase_ = SubPhase::Gap;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Gap && stageElapsed_ >= kGapAfterArrival1Sec) {
          enterStage(FirstArrivalStage::Arrival2, SubPhase::Showing);
        }
        break;

      case FirstArrivalStage::Arrival2:
        if (phase_ == SubPhase::Delay && stageElapsed_ >= kResumePauseSec) {
          phase_ = SubPhase::Showing;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kLineArrival2Sec) {
          phase_ = SubPhase::Gap;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Gap && stageElapsed_ >= kGapAfterArrival2Sec) {
          if (cursorContactSeen_) {
            enterStage(FirstArrivalStage::WhoAreYou, SubPhase::Delay);
          } else {
            enterStage(FirstArrivalStage::AwaitContact, SubPhase::Showing);
          }
        }
        break;

      case FirstArrivalStage::AwaitContact:
        if (cursorContactSeen_ && !userBusy) {
          enterStage(FirstArrivalStage::WhoAreYou, SubPhase::Delay);
        } else if (stageElapsed_ >= kAwaitContactTimeoutSec) {
          enterStage(FirstArrivalStage::Hungry1, SubPhase::Showing);
        }
        break;

      case FirstArrivalStage::WhoAreYou:
        if (phase_ == SubPhase::Delay && stageElapsed_ >= kWhoDelaySec && !userBusy) {
          phase_ = SubPhase::Showing;
          stageElapsed_ = 0.0f;
          if (!whoNoticeFired_) {
            whoNoticeFired_ = true;
            triggerCuriousNotice = true;
          }
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kLineWhoSec) {
          phase_ = SubPhase::Gap;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Gap && stageElapsed_ >= kGapAfterWhoSec) {
          enterStage(FirstArrivalStage::Hungry1, SubPhase::Showing);
        }
        break;

      case FirstArrivalStage::Hungry1:
        if (phase_ == SubPhase::Delay && stageElapsed_ >= kResumePauseSec) {
          phase_ = SubPhase::Showing;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kLineHungry1Sec) {
          phase_ = SubPhase::Gap;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Gap && stageElapsed_ >= kGapAfterHungry1Sec) {
          enterStage(FirstArrivalStage::Hungry2, SubPhase::Showing);
        }
        break;

      case FirstArrivalStage::Hungry2:
        if (phase_ == SubPhase::Delay && stageElapsed_ >= kResumePauseSec) {
          phase_ = SubPhase::Showing;
          stageElapsed_ = 0.0f;
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kLineHungry2Sec) {
          complete("completed-sequence");
        }
        break;

      case FirstArrivalStage::FedThanks:
        if (phase_ == SubPhase::Delay) {
          const bool readyToThank =
              input.feedingPhase == FeedingPhase::Eating ||
              input.feedingPhase == FeedingPhase::Finishing ||
              input.feedingPhase == FeedingPhase::Satisfied ||
              input.feedingPhase == FeedingPhase::Returning ||
              (input.feedingPhase == FeedingPhase::None && !input.hasActiveSeed && stageElapsed_ >= 0.45f) ||
              stageElapsed_ >= 7.0f;
          if (readyToThank && !input.higherPriorityBubbleActive) {
            phase_ = SubPhase::Showing;
            stageElapsed_ = 0.0f;
          }
        } else if (phase_ == SubPhase::Showing && stageElapsed_ >= kFedThanksDurationSec) {
          complete("completed-with-seed");
        }
        break;

      case FirstArrivalStage::Done:
      default:
        break;
    }
  }

  out.active = active_;
  out.stage = stage_;
  out.behaviorMode = computeBehaviorMode();
  if (!input.higherPriorityBubbleActive) {
    out.hasBubble = buildCurrentBubble(out.bubble);
  }
  out.triggerCuriousNotice = triggerCuriousNotice;
  out.progressPatches = std::move(pendingPatches_);
  pendingPatches_.clear();
  return out;
}

} // namespace ponpon
