#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "reminders.hpp"
#include "win_theme.hpp"

namespace ponpon {

struct RemindersPanelCallbacks {
  std::function<bool(const ReminderDraft& draft, std::string& outErr)> onCreate;
  std::function<bool(const std::string& id, const ReminderDraft& draft, std::string& outErr)> onUpdate;
  std::function<void(const std::string& id)> onDelete;
  std::function<void(bool enabled)> onToggleDesktopNotifications;
  std::function<void(const std::string& id)> onAcknowledgeMissed; // empty = all
  std::function<void()> onClosed;
};

// Warm cream & honey-amber Reminders manager panel matching Break Together / Anti-Distraction spacing.
class RemindersPanelWindow {
 public:
  RemindersPanelWindow() = default;
  ~RemindersPanelWindow();

  RemindersPanelWindow(const RemindersPanelWindow&) = delete;
  RemindersPanelWindow& operator=(const RemindersPanelWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, RemindersPanelCallbacks callbacks);
  void destroy();

  void openNear(
      const ui::PanelAnchor& anchor,
      const ReminderSnapshot& snap);
  void updateSnapshot(const ReminderSnapshot& snap);
  void close();

  bool isOpen() const { return open_; }
  HWND hwnd() const { return hwnd_; }

 private:
  enum class PickerKind : uint8_t {
    None = 0,
    Calendar = 1,
    Time = 2
  };

  struct HitItem {
    RECT rc{};
    int id = 0;
    int itemIndex = -1;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  static LRESULT CALLBACK popupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handlePopupMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void computeLayout();
  void render();
  void openPopup(PickerKind kind);
  void closePopup();
  void renderPopup();
  void openNewForm();
  void openEditForm(int itemIndex);
  void closeForm();
  void submitForm();
  void pasteIntoTitle();
  void syncDateTimeStrings();
  void setSelectedYmd(int y, int m, int d);
  void shiftCalendarMonth(int deltaMonths);
  int currentListMaxVisible() const;
  int currentCardHeightLogical() const;

  HWND hwnd_ = nullptr;
  HWND popupHwnd_ = nullptr;
  RemindersPanelCallbacks cb_{};
  bool open_ = false;
  float dpiScale_ = 1.0f;

  ui::PanelAnchor anchor_{};
  RECT workArea_{0, 0, 1280, 720};
  int winW_ = 396;
  int winH_ = 286;
  int cardX_ = 14;
  int cardY_ = 14;
  int cardW_ = 368;
  int cardH_ = 258;
  int posX_ = 0;
  int posY_ = 0;

  bool formOpen_ = false;
  PickerKind activePicker_ = PickerKind::None;
  std::string editingId_;
  std::wstring titleText_;
  std::wstring dateText_;
  std::wstring timeText_;
  int selYear_ = 2026;
  int selMonth_ = 12;
  int selDay_ = 20;
  int calViewYear_ = 2026;
  int calViewMonth_ = 12;
  int selHour24_ = 12;
  int selMinute_ = 0;
  int earlyMinutes_ = 0;
  std::wstring errorText_;

  bool caretOn_ = true;
  int scrollIdx_ = 0;
  int hoveredId_ = -1;
  int hoveredIdx_ = -1;
  bool trackingMouse_ = false;

  // Floating minimal Date/Time popup state (does not resize main panel)
  RECT rcDateTrigger_{};
  RECT rcTimeTrigger_{};
  int popX_ = 0;
  int popY_ = 0;
  int popW_ = 228;
  int popH_ = 220;
  int popHoveredId_ = -1;
  bool popTrackingMouse_ = false;
  int hourScroll_ = 0;
  int minScroll_ = 0;
  RECT rcPopHourCol_{};
  RECT rcPopMinCol_{};
  std::vector<HitItem> popHits_;

  ReminderSnapshot snap_{};
  std::vector<HitItem> hits_;
  std::chrono::steady_clock::time_point openedAt_{};
  UINT_PTR caretTimerId_ = 1;
};

// Warm cream speech bubble anchored above Ponpon when a reminder fires (early or due).
// Hovering pauses the auto-dismiss timer. Displays 1/N queue badge when multiple are queued.
class ReminderBubbleWindow {
 public:
  ReminderBubbleWindow() = default;
  ~ReminderBubbleWindow();

  ReminderBubbleWindow(const ReminderBubbleWindow&) = delete;
  ReminderBubbleWindow& operator=(const ReminderBubbleWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, std::function<void(const std::string& bubbleId)> onDismiss);
  void destroy();

  void syncAndTick(
      const std::vector<ReminderBubbleItem>& queue,
      float anchorX,
      float anchorTopY,
      float anchorBottomY,
      const RECT& workArea,
      float dpiScale,
      bool petAvailable);

  void hide();
  bool isVisible() const { return visible_; }
  RECT windowRect() const { return RECT{posX_, posY_, posX_ + winW_, posY_ + winH_}; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render(float alpha);
  void triggerDismiss();

  HWND hwnd_ = nullptr;
  std::function<void(const std::string&)> onDismiss_{};
  bool visible_ = false;
  bool hovered_ = false;
  int hoveredBtn_ = 0; // 0=none, 1=close, 2=dismiss
  bool trackingMouse_ = false;
  bool tailOnTop_ = false;
  float tailOffsetX_ = 140.0f;
  float dpiScale_ = 1.0f;

  int winW_ = 296;
  int winH_ = 140;
  int cardX_ = 12;
  int cardY_ = 12;
  int cardW_ = 272;
  int cardH_ = 104;
  int posX_ = 0;
  int posY_ = 0;
  RECT rcClose_{};
  RECT rcDismiss_{};

  std::string currentBubbleId_;
  ReminderBubbleItem currentItem_{};
  int queueCount_ = 0;
  int fadeElapsedMs_ = 0;
  int elapsedHoverPausedMs_ = 0;
  int durationMs_ = 22000;
  std::chrono::steady_clock::time_point lastTick_{};
  int lastAlphaByte_ = -1;
};

// Compact cream pill above Ponpon's head showing missed reminders; click to expand & dismiss.
class MissedReminderBadgeWindow {
 public:
  MissedReminderBadgeWindow() = default;
  ~MissedReminderBadgeWindow();

  MissedReminderBadgeWindow(const MissedReminderBadgeWindow&) = delete;
  MissedReminderBadgeWindow& operator=(const MissedReminderBadgeWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, std::function<void(const std::string& id)> onAcknowledge);
  void destroy();

  void syncAndPosition(
      const std::vector<ReminderItem>& missedUnacked,
      float anchorX,
      float anchorTopY,
      const RECT& workArea,
      float dpiScale,
      bool bubbleVisible,
      const RECT& bubbleRect);

  void hide();
  bool isVisible() const { return visible_; }

 private:
  struct HitItem {
    RECT rc{};
    int id = 0; // 1=pill, 2=dismissAll, 3=dismissOne
    std::string reminderId;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render();

  HWND hwnd_ = nullptr;
  std::function<void(const std::string&)> onAcknowledge_{};
  bool visible_ = false;
  bool expanded_ = false;
  bool trackingMouse_ = false;
  int hoveredHit_ = -1;
  float dpiScale_ = 1.0f;

  int winW_ = 180;
  int winH_ = 48;
  int posX_ = 0;
  int posY_ = 0;

  std::vector<ReminderItem> items_;
  std::vector<HitItem> hits_;
  std::string lastSignature_;
};

} // namespace ponpon
