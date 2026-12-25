#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ponpon {

constexpr int kMaxReminderTitleLen = 240;

enum class ReminderBubbleKind : uint8_t {
  Early = 0,
  Due = 1
};

struct ReminderItem {
  std::string id;
  std::string title;
  std::string dateStr; // YYYY-MM-DD (local)
  std::string timeStr; // HH:MM (24-hour local)
  int64_t scheduledAtMs = 0;
  int earlyReminderMinutes = 0;
  bool earlyDelivered = false;
  bool delivered = false;
  bool missed = false;
  bool missedAcknowledged = false;
  bool dismissed = false;
  bool desktopNotified = false;
  int64_t createdAtMs = 0;
  int64_t firedAtMs = 0;
};

struct ReminderBubbleItem {
  std::string id;
  std::string reminderId;
  ReminderBubbleKind kind = ReminderBubbleKind::Due;
  std::string title;
  int64_t scheduledAtMs = 0;
  int earlyMinutes = 0;
  int64_t createdAtMs = 0;
  bool desktopNotified = false;
};

struct ReminderSettings {
  bool desktopNotificationsEnabled = false;
};

struct ReminderDraft {
  std::string title;
  std::string dateStr;
  std::string timeStr;
  int earlyReminderMinutes = 0;
};

struct ReminderNotificationEvent {
  std::string reminderId;
  ReminderBubbleKind kind = ReminderBubbleKind::Due;
  std::string title;
  std::string body;
};

struct ReminderSnapshot {
  std::vector<ReminderItem> reminders;
  std::vector<ReminderBubbleItem> activeBubbles;
  std::vector<ReminderItem> missedUnacked;
  ReminderSettings settings;
  int upcomingCount = 0;
  int missedCount = 0;
};

// Pure helpers (exact parity with Electron reminders spec).
int64_t currentEpochMs();
bool isValidEarlyMinutes(int mins);
int sanitizeEarlyMinutes(int mins);
std::string formatEarlyLabel(int mins);
std::string normalizeReminderTitle(const std::string& raw);
size_t countUtf8Codepoints(const std::string& s);
std::pair<std::string, std::string> getDefaultReminderDateTime(int64_t nowMs, int offsetMinutes = 10);
bool parseLocalDateTime(
    const std::string& dateStr,
    const std::string& timeStr,
    int64_t& outMs,
    std::string& outErr);
bool validateReminderDraft(
    const ReminderDraft& draft,
    int64_t nowMs,
    std::string& outTitle,
    int64_t& outScheduledAtMs,
    std::string& outErr);
std::string formatReminderTimeDisplay(int64_t scheduledAtMs, int64_t nowMs);
int getBubbleAutoDismissMs(const std::string& title);

// Platform-independent Reminders state engine & persistence serializer.
class RemindersEngine {
 public:
  bool createReminder(
      const ReminderDraft& draft,
      int64_t nowMs,
      std::string& outErr,
      ReminderItem* outItem = nullptr);

  bool updateReminder(
      const std::string& id,
      const ReminderDraft& draft,
      int64_t nowMs,
      std::string& outErr,
      ReminderItem* outItem = nullptr);

  bool deleteReminder(const std::string& id);
  void setDesktopNotificationsEnabled(bool enabled);

  bool dismissBubble(const std::string& bubbleId);
  bool acknowledgeMissed(const std::string& reminderId = "");

  std::vector<ReminderNotificationEvent> tick(
      int64_t nowMs,
      bool petAvailable,
      bool& outDirty);

  ReminderSnapshot snapshot() const;
  const ReminderSettings& settings() const { return settings_; }
  const std::vector<ReminderItem>& reminders() const { return reminders_; }
  const std::vector<ReminderBubbleItem>& activeBubbles() const { return activeBubbles_; }

  std::string serialize() const;
  bool deserialize(const std::string& data, int64_t nowMs, bool& outChanged);

 private:
  void sortReminders();
  void removeBubblesForReminder(const std::string& reminderId);
  bool hasBubbleFor(const std::string& reminderId, ReminderBubbleKind kind) const;
  std::string makeUniqueId(const char* prefix, int64_t nowMs);

  std::vector<ReminderItem> reminders_;
  std::vector<ReminderBubbleItem> activeBubbles_;
  ReminderSettings settings_{};
  uint64_t idCounter_ = 1;
};

} // namespace ponpon
