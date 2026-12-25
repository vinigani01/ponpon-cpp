#include "reminders.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>

namespace ponpon {
namespace {

constexpr int kValidEarlyOptions[] = {0, 5, 10, 15, 30, 60};
constexpr const char* kMonthNames[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool toLocalTm(int64_t epochMs, std::tm& outTm) {
  const time_t sec = static_cast<time_t>(epochMs / 1000);
#ifdef _WIN32
  return localtime_s(&outTm, &sec) == 0;
#else
  return localtime_r(&sec, &outTm) != nullptr;
#endif
}

bool isDigitChar(char c) {
  return c >= '0' && c <= '9';
}

bool parseExactUint(const std::string& s, size_t pos, size_t count, int& outVal) {
  if (pos + count > s.size()) return false;
  int v = 0;
  for (size_t i = 0; i < count; ++i) {
    const char c = s[pos + i];
    if (!isDigitChar(c)) return false;
    v = v * 10 + static_cast<int>(c - '0');
  }
  outVal = v;
  return true;
}

std::string trimAsciiWhitespace(const std::string& s) {
  size_t b = 0;
  while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\n' || s[b] == '\r')) {
    ++b;
  }
  size_t e = s.size();
  while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\n' || s[e - 1] == '\r')) {
    --e;
  }
  return s.substr(b, e - b);
}

std::string formatClock12(int hour24, int minute) {
  const char* suffix = (hour24 >= 12) ? "PM" : "AM";
  int h12 = hour24 % 12;
  if (h12 == 0) h12 = 12;
  char buf[32] = {};
  std::snprintf(buf, sizeof(buf), "%d:%02d %s", h12, minute, suffix);
  return std::string(buf);
}

std::string escapeField(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (char c : raw) {
    switch (c) {
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(c); break;
    }
  }
  return out;
}

std::string unescapeField(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '\\' && i + 1 < raw.size()) {
      const char next = raw[++i];
      switch (next) {
        case '\\': out.push_back('\\'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: out.push_back(next); break;
      }
    } else {
      out.push_back(raw[i]);
    }
  }
  return out;
}

int64_t parseI64(const std::string& s, int64_t fallback = 0) {
  if (s.empty()) return fallback;
  char* end = nullptr;
  const long long v = std::strtoll(s.c_str(), &end, 10);
  if (end == s.c_str()) return fallback;
  return static_cast<int64_t>(v);
}

int parseInt(const std::string& s, int fallback = 0) {
  return static_cast<int>(parseI64(s, fallback));
}

bool parseBool(const std::string& s) {
  return s == "1" || s == "true" || s == "TRUE";
}

bool isSameDay(const std::tm& a, const std::tm& b) {
  return a.tm_year == b.tm_year && a.tm_mon == b.tm_mon && a.tm_mday == b.tm_mday;
}

std::string sanitizeTitleForNotification(const std::string& title) {
  std::string out;
  out.reserve(title.size());
  for (char c : title) {
    if (c == '\n' || c == '\r' || c == '\t') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
    } else {
      out.push_back(c);
    }
  }
  return trimAsciiWhitespace(out);
}

} // namespace

int64_t currentEpochMs() {
  using namespace std::chrono;
  return static_cast<int64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

bool isValidEarlyMinutes(int mins) {
  for (int opt : kValidEarlyOptions) {
    if (opt == mins) return true;
  }
  return false;
}

int sanitizeEarlyMinutes(int mins) {
  return isValidEarlyMinutes(mins) ? mins : 0;
}

std::string formatEarlyLabel(int mins) {
  switch (mins) {
    case 5: return "5m";
    case 10: return "10m";
    case 15: return "15m";
    case 30: return "30m";
    case 60: return "1h";
    default: return "None";
  }
}

size_t countUtf8Codepoints(const std::string& s) {
  size_t count = 0;
  for (unsigned char c : s) {
    if ((c & 0xC0u) != 0x80u) ++count;
  }
  return count;
}

std::string normalizeReminderTitle(const std::string& raw) {
  std::string cleaned;
  cleaned.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    const unsigned char uc = static_cast<unsigned char>(raw[i]);
    if (raw[i] == '\r') {
      if (i + 1 < raw.size() && raw[i + 1] == '\n') continue;
      cleaned.push_back('\n');
    } else if (raw[i] == '\n') {
      cleaned.push_back('\n');
    } else if (raw[i] == '\t') {
      cleaned.push_back(' ');
    } else if (uc >= 32 && uc != 127) {
      cleaned.push_back(raw[i]);
    }
  }
  return trimAsciiWhitespace(cleaned);
}

std::pair<std::string, std::string> getDefaultReminderDateTime(int64_t nowMs, int offsetMinutes) {
  const int64_t targetMs = nowMs + static_cast<int64_t>(std::max(1, offsetMinutes)) * 60000;
  std::tm t{};
  if (!toLocalTm(targetMs, t)) {
    return {"2026-01-01", "12:00"};
  }
  char dateBuf[32] = {};
  char timeBuf[32] = {};
  std::snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", t.tm_hour, t.tm_min);
  return {std::string(dateBuf), std::string(timeBuf)};
}

bool parseLocalDateTime(
    const std::string& dateStr,
    const std::string& timeStr,
    int64_t& outMs,
    std::string& outErr) {
  const std::string dTrim = trimAsciiWhitespace(dateStr);
  const std::string tTrim = trimAsciiWhitespace(timeStr);

  if (dTrim.size() != 10 || dTrim[4] != '-' || dTrim[7] != '-') {
    outErr = "Use date format YYYY-MM-DD.";
    return false;
  }
  int year = 0;
  int month = 0;
  int day = 0;
  if (!parseExactUint(dTrim, 0, 4, year) ||
      !parseExactUint(dTrim, 5, 2, month) ||
      !parseExactUint(dTrim, 8, 2, day)) {
    outErr = "Use date format YYYY-MM-DD.";
    return false;
  }
  if (year < 1970 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31) {
    outErr = "Enter a valid calendar date.";
    return false;
  }

  if (tTrim.size() != 5 || tTrim[2] != ':') {
    outErr = "Use 24-hour time format HH:MM.";
    return false;
  }
  int hour = 0;
  int minute = 0;
  if (!parseExactUint(tTrim, 0, 2, hour) || !parseExactUint(tTrim, 3, 2, minute)) {
    outErr = "Use 24-hour time format HH:MM.";
    return false;
  }
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
    outErr = "Enter a valid time (00:00 to 23:59).";
    return false;
  }

  std::tm tmVal{};
  tmVal.tm_year = year - 1900;
  tmVal.tm_mon = month - 1;
  tmVal.tm_mday = day;
  tmVal.tm_hour = hour;
  tmVal.tm_min = minute;
  tmVal.tm_sec = 0;
  tmVal.tm_isdst = -1;

  const time_t epochSec = std::mktime(&tmVal);
  if (epochSec == static_cast<time_t>(-1)) {
    outErr = "That date and time could not be resolved.";
    return false;
  }

  // Verify calendar validity (catches Feb 30, Apr 31) and spring-forward DST gaps.
  if (tmVal.tm_year != year - 1900 || tmVal.tm_mon != month - 1 || tmVal.tm_mday != day) {
    outErr = "That calendar date does not exist.";
    return false;
  }
  if (tmVal.tm_hour != hour || tmVal.tm_min != minute) {
    outErr = "That time falls in a daylight saving gap.";
    return false;
  }

  outMs = static_cast<int64_t>(epochSec) * 1000;
  return true;
}

bool validateReminderDraft(
    const ReminderDraft& draft,
    int64_t nowMs,
    std::string& outTitle,
    int64_t& outScheduledAtMs,
    std::string& outErr) {
  outTitle = normalizeReminderTitle(draft.title);
  if (outTitle.empty()) {
    outErr = "Please enter a reminder message.";
    return false;
  }
  if (countUtf8Codepoints(outTitle) > static_cast<size_t>(kMaxReminderTitleLen)) {
    outErr = "Keep reminder messages under 240 characters.";
    return false;
  }
  if (!isValidEarlyMinutes(draft.earlyReminderMinutes)) {
    outErr = "Choose a valid early reminder offset.";
    return false;
  }
  if (!parseLocalDateTime(draft.dateStr, draft.timeStr, outScheduledAtMs, outErr)) {
    return false;
  }
  if (outScheduledAtMs <= nowMs) {
    outErr = "Please choose a time in the future.";
    return false;
  }
  outErr.clear();
  return true;
}

std::string formatReminderTimeDisplay(int64_t scheduledAtMs, int64_t nowMs) {
  std::tm target{};
  std::tm nowTm{};
  if (!toLocalTm(scheduledAtMs, target) || !toLocalTm(nowMs, nowTm)) {
    return "";
  }
  const std::string clock = formatClock12(target.tm_hour, target.tm_min);
  if (isSameDay(target, nowTm)) {
    return "Today \xC2\xB7 " + clock;
  }

  // Compute tomorrow's local calendar date safely by adding 24h to noon of nowTm.
  std::tm noonTm = nowTm;
  noonTm.tm_hour = 12;
  noonTm.tm_min = 0;
  noonTm.tm_sec = 0;
  noonTm.tm_isdst = -1;
  noonTm.tm_mday += 1;
  std::mktime(&noonTm);
  if (isSameDay(target, noonTm)) {
    return "Tomorrow \xC2\xB7 " + clock;
  }

  const char* mon = (target.tm_mon >= 0 && target.tm_mon < 12) ? kMonthNames[target.tm_mon] : "Jan";
  char buf[64] = {};
  if (target.tm_year != nowTm.tm_year) {
    std::snprintf(buf, sizeof(buf), "%s %d, %d \xC2\xB7 %s", mon, target.tm_mday, target.tm_year + 1900, clock.c_str());
  } else {
    std::snprintf(buf, sizeof(buf), "%s %d \xC2\xB7 %s", mon, target.tm_mday, clock.c_str());
  }
  return std::string(buf);
}

int getBubbleAutoDismissMs(const std::string& title) {
  const int len = static_cast<int>(countUtf8Codepoints(title));
  return 22000 + std::min(10000, len * 45);
}

std::string RemindersEngine::makeUniqueId(const char* prefix, int64_t nowMs) {
  char buf[64] = {};
  std::snprintf(buf, sizeof(buf), "%s-%lld-%llu", prefix, static_cast<long long>(nowMs), static_cast<unsigned long long>(idCounter_++));
  return std::string(buf);
}

void RemindersEngine::sortReminders() {
  std::sort(reminders_.begin(), reminders_.end(), [](const ReminderItem& a, const ReminderItem& b) {
    if (a.scheduledAtMs != b.scheduledAtMs) return a.scheduledAtMs < b.scheduledAtMs;
    return a.createdAtMs < b.createdAtMs;
  });
}

void RemindersEngine::removeBubblesForReminder(const std::string& reminderId) {
  activeBubbles_.erase(
      std::remove_if(activeBubbles_.begin(), activeBubbles_.end(), [&](const ReminderBubbleItem& b) {
        return b.reminderId == reminderId;
      }),
      activeBubbles_.end());
}

bool RemindersEngine::hasBubbleFor(const std::string& reminderId, ReminderBubbleKind kind) const {
  for (const auto& b : activeBubbles_) {
    if (b.reminderId == reminderId && b.kind == kind) return true;
  }
  return false;
}

bool RemindersEngine::createReminder(
    const ReminderDraft& draft,
    int64_t nowMs,
    std::string& outErr,
    ReminderItem* outItem) {
  std::string cleanTitle;
  int64_t scheduledMs = 0;
  if (!validateReminderDraft(draft, nowMs, cleanTitle, scheduledMs, outErr)) {
    return false;
  }

  const int earlyMins = sanitizeEarlyMinutes(draft.earlyReminderMinutes);
  const bool earlyAlreadyPassed = (earlyMins == 0) || ((scheduledMs - static_cast<int64_t>(earlyMins) * 60000) <= nowMs);

  ReminderItem item;
  item.id = makeUniqueId("rem", nowMs);
  item.title = cleanTitle;
  item.dateStr = trimAsciiWhitespace(draft.dateStr);
  item.timeStr = trimAsciiWhitespace(draft.timeStr);
  item.scheduledAtMs = scheduledMs;
  item.earlyReminderMinutes = earlyMins;
  item.earlyDelivered = earlyAlreadyPassed;
  item.delivered = false;
  item.missed = false;
  item.missedAcknowledged = false;
  item.dismissed = false;
  item.desktopNotified = false;
  item.createdAtMs = nowMs;
  item.firedAtMs = 0;

  reminders_.push_back(item);
  sortReminders();
  if (outItem) *outItem = item;
  return true;
}

bool RemindersEngine::updateReminder(
    const std::string& id,
    const ReminderDraft& draft,
    int64_t nowMs,
    std::string& outErr,
    ReminderItem* outItem) {
  auto it = std::find_if(reminders_.begin(), reminders_.end(), [&](const ReminderItem& r) {
    return r.id == id;
  });
  if (it == reminders_.end()) {
    outErr = "Reminder was not found.";
    return false;
  }

  std::string cleanTitle;
  int64_t scheduledMs = 0;
  if (!validateReminderDraft(draft, nowMs, cleanTitle, scheduledMs, outErr)) {
    return false;
  }

  const int earlyMins = sanitizeEarlyMinutes(draft.earlyReminderMinutes);
  const bool earlyAlreadyPassed = (earlyMins == 0) || ((scheduledMs - static_cast<int64_t>(earlyMins) * 60000) <= nowMs);

  it->title = cleanTitle;
  it->dateStr = trimAsciiWhitespace(draft.dateStr);
  it->timeStr = trimAsciiWhitespace(draft.timeStr);
  it->scheduledAtMs = scheduledMs;
  it->earlyReminderMinutes = earlyMins;
  it->earlyDelivered = earlyAlreadyPassed;
  it->delivered = false;
  it->missed = false;
  it->missedAcknowledged = false;
  it->dismissed = false;
  it->desktopNotified = false;
  it->firedAtMs = 0;

  removeBubblesForReminder(id);
  ReminderItem copy = *it;
  sortReminders();
  if (outItem) *outItem = copy;
  return true;
}

bool RemindersEngine::deleteReminder(const std::string& id) {
  const size_t before = reminders_.size();
  reminders_.erase(
      std::remove_if(reminders_.begin(), reminders_.end(), [&](const ReminderItem& r) {
        return r.id == id;
      }),
      reminders_.end());
  removeBubblesForReminder(id);
  return reminders_.size() != before;
}

void RemindersEngine::setDesktopNotificationsEnabled(bool enabled) {
  settings_.desktopNotificationsEnabled = enabled;
}

bool RemindersEngine::dismissBubble(const std::string& bubbleId) {
  auto it = std::find_if(activeBubbles_.begin(), activeBubbles_.end(), [&](const ReminderBubbleItem& b) {
    return b.id == bubbleId;
  });
  if (it == activeBubbles_.end()) return false;

  const std::string remId = it->reminderId;
  const ReminderBubbleKind kind = it->kind;
  activeBubbles_.erase(it);

  if (kind == ReminderBubbleKind::Due) {
    for (auto& r : reminders_) {
      if (r.id == remId) {
        r.dismissed = true;
        break;
      }
    }
    return true;
  }
  return false;
}

bool RemindersEngine::acknowledgeMissed(const std::string& reminderId) {
  bool changed = false;
  for (auto& r : reminders_) {
    if (r.missed && !r.missedAcknowledged && (reminderId.empty() || r.id == reminderId)) {
      r.missedAcknowledged = true;
      r.dismissed = true;
      changed = true;
    }
  }
  return changed;
}

std::vector<ReminderNotificationEvent> RemindersEngine::tick(
    int64_t nowMs,
    bool petAvailable,
    bool& outDirty) {
  std::vector<ReminderNotificationEvent> events;
  outDirty = false;

  for (auto& r : reminders_) {
    if (!r.delivered && nowMs >= r.scheduledAtMs) {
      r.delivered = true;
      r.earlyDelivered = true;
      r.firedAtMs = nowMs;
      outDirty = true;

      if (!petAvailable) {
        r.missed = true;
        r.missedAcknowledged = false;
      } else {
        r.missed = false;
        if (!hasBubbleFor(r.id, ReminderBubbleKind::Due)) {
          ReminderBubbleItem b;
          b.id = makeUniqueId("bub", nowMs);
          b.reminderId = r.id;
          b.kind = ReminderBubbleKind::Due;
          b.title = r.title;
          b.scheduledAtMs = r.scheduledAtMs;
          b.earlyMinutes = r.earlyReminderMinutes;
          b.createdAtMs = nowMs;
          b.desktopNotified = false;
          if (settings_.desktopNotificationsEnabled) {
            b.desktopNotified = true;
            r.desktopNotified = true;
            events.push_back({r.id, ReminderBubbleKind::Due, "Ponpon Reminder", sanitizeTitleForNotification(r.title)});
          }
          activeBubbles_.push_back(std::move(b));
        }
      }
    } else if (r.earlyReminderMinutes > 0 && !r.earlyDelivered && !r.delivered && petAvailable) {
      const int64_t earlyAtMs = r.scheduledAtMs - static_cast<int64_t>(r.earlyReminderMinutes) * 60000;
      if (nowMs >= earlyAtMs && nowMs < r.scheduledAtMs) {
        r.earlyDelivered = true;
        outDirty = true;
        if (!hasBubbleFor(r.id, ReminderBubbleKind::Early)) {
          ReminderBubbleItem b;
          b.id = makeUniqueId("bub", nowMs);
          b.reminderId = r.id;
          b.kind = ReminderBubbleKind::Early;
          b.title = r.title;
          b.scheduledAtMs = r.scheduledAtMs;
          b.earlyMinutes = r.earlyReminderMinutes;
          b.createdAtMs = nowMs;
          b.desktopNotified = false;
          if (settings_.desktopNotificationsEnabled) {
            b.desktopNotified = true;
            char hdr[64] = {};
            std::snprintf(hdr, sizeof(hdr), "Reminder in %d min", r.earlyReminderMinutes);
            events.push_back({r.id, ReminderBubbleKind::Early, std::string(hdr), sanitizeTitleForNotification(r.title)});
          }
          activeBubbles_.push_back(std::move(b));
        }
      }
    }
  }

  return events;
}

ReminderSnapshot RemindersEngine::snapshot() const {
  ReminderSnapshot snap;
  snap.reminders = reminders_;
  snap.activeBubbles = activeBubbles_;
  snap.settings = settings_;
  for (const auto& r : reminders_) {
    if (!r.delivered) {
      ++snap.upcomingCount;
    } else if (r.missed && !r.missedAcknowledged) {
      snap.missedUnacked.push_back(r);
      ++snap.missedCount;
    }
  }
  return snap;
}

std::string RemindersEngine::serialize() const {
  std::ostringstream oss;
  oss << "v=1\n";
  oss << "desktop_notifications=" << (settings_.desktopNotificationsEnabled ? "1" : "0") << "\n";
  for (const auto& r : reminders_) {
    oss << "reminder="
        << escapeField(r.id) << "\t"
        << escapeField(r.title) << "\t"
        << escapeField(r.dateStr) << "\t"
        << escapeField(r.timeStr) << "\t"
        << r.scheduledAtMs << "\t"
        << r.earlyReminderMinutes << "\t"
        << (r.earlyDelivered ? 1 : 0) << "\t"
        << (r.delivered ? 1 : 0) << "\t"
        << (r.missed ? 1 : 0) << "\t"
        << (r.missedAcknowledged ? 1 : 0) << "\t"
        << (r.dismissed ? 1 : 0) << "\t"
        << (r.desktopNotified ? 1 : 0) << "\t"
        << r.createdAtMs << "\t"
        << r.firedAtMs << "\n";
  }
  return oss.str();
}

bool RemindersEngine::deserialize(const std::string& data, int64_t nowMs, bool& outChanged) {
  outChanged = false;
  reminders_.clear();
  activeBubbles_.clear();
  settings_ = {};

  std::istringstream iss(data);
  std::string line;
  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;

    if (line.rfind("desktop_notifications=", 0) == 0) {
      settings_.desktopNotificationsEnabled = parseBool(line.substr(22));
      continue;
    }
    if (line.rfind("reminder=", 0) != 0) continue;

    const std::string payload = line.substr(9);
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= payload.size()) {
      const size_t tab = payload.find('\t', start);
      if (tab == std::string::npos) {
        parts.push_back(payload.substr(start));
        break;
      }
      parts.push_back(payload.substr(start, tab - start));
      start = tab + 1;
    }
    if (parts.size() < 13) continue;

    ReminderItem r;
    r.id = unescapeField(parts[0]);
    r.title = normalizeReminderTitle(unescapeField(parts[1]));
    r.dateStr = trimAsciiWhitespace(unescapeField(parts[2]));
    r.timeStr = trimAsciiWhitespace(unescapeField(parts[3]));
    r.scheduledAtMs = parseI64(parts[4], 0);
    r.earlyReminderMinutes = sanitizeEarlyMinutes(parseInt(parts[5], 0));
    r.earlyDelivered = parseBool(parts[6]);
    r.delivered = parseBool(parts[7]);
    r.missed = parseBool(parts[8]);
    r.missedAcknowledged = parseBool(parts[9]);
    r.dismissed = parseBool(parts[10]);
    r.desktopNotified = parseBool(parts[11]);
    r.createdAtMs = parseI64(parts[12], nowMs);
    r.firedAtMs = (parts.size() >= 14) ? parseI64(parts[13], 0) : 0;

    if (r.id.empty() || r.title.empty() || r.scheduledAtMs <= 0) {
      outChanged = true;
      continue;
    }

    // Electron parity: any undelivered reminder already past due becomes missed on load.
    if (!r.delivered && r.scheduledAtMs <= nowMs) {
      r.delivered = true;
      r.earlyDelivered = true;
      r.missed = true;
      r.missedAcknowledged = false;
      r.firedAtMs = nowMs;
      outChanged = true;
    }
    reminders_.push_back(std::move(r));
  }

  sortReminders();
  return true;
}

} // namespace ponpon
