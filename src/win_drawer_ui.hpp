#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shellapi.h>

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "file_drawer.hpp"
#include "win_theme.hpp"

namespace ponpon {

enum class UiIcon : uint8_t {
  None = 0,
  Seed,
  Ball,
  Kick,
  Zoomies,
  Nap,
  Wake,
  Hide,
  Folder,
  House,
  Upright,
  Reset,
  OpenExternal,
  Reveal,
  Trash,
  Close,
  Check,
  Quit,
  Clock,
  Shield,
  Bell,
  More,
  Back,
  Warning,
  Power,
  FileDoc,
  FileImg,
  FileCode,
  FileZip,
  FilePdf,
  FileXls,
  FileVid,
  FileAud,
  FileGeneric
};

struct ModernMenuQuickAction {
  UINT cmdId = 0;
  UiIcon icon = UiIcon::None;
  std::wstring label;
  bool active = false;
  bool disabled = false;
};

struct ModernMenuScaleOption {
  UINT cmdId = 0;
  std::wstring label;
  bool selected = false;
};

enum class ModernMenuItemKind : uint8_t {
  Action = 0,
  Separator,
  ScaleRow,
  InfoFooter
};

struct ModernMenuItem {
  ModernMenuItemKind kind = ModernMenuItemKind::Action;
  UINT cmdId = 0;
  UiIcon icon = UiIcon::None;
  std::wstring label;
  std::wstring hint; // right-aligned muted shortcut / count / hint
  bool checked = false;
  bool disabled = false;
  bool destructive = false;
  bool keepOpen = false;
  bool showChevron = false;
  std::vector<ModernMenuScaleOption> scaleOptions;
  bool isToggle = false;
};

struct ModernMenuSpec {
  std::vector<ModernMenuQuickAction> quickActions;
  std::vector<ModernMenuItem> items;
  int minWidthPx = 248;
};

// Windows 11 Fluent dark translucent context menu popup (matches native Win11 menu aesthetic).
class ModernMenuWindow {
 public:
  ModernMenuWindow() = default;
  ~ModernMenuWindow();

  ModernMenuWindow(const ModernMenuWindow&) = delete;
  ModernMenuWindow& operator=(const ModernMenuWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd);
  void destroy();

  void showAt(
      int screenX,
      int screenY,
      const RECT& workArea,
      float dpiScale,
      ModernMenuSpec spec,
      std::function<void(UINT)> onCommand,
      std::function<void()> onClosed = {});
  void showAnchored(
      const ui::PanelAnchor& anchor,
      ModernMenuSpec spec,
      std::function<void(UINT)> onCommand,
      std::function<void()> onClosed = {});
  void replaceSpec(ModernMenuSpec spec);
  void close();
  bool isOpen() const { return open_; }
  HWND hwnd() const { return hwnd_; }

 private:
  struct HitRect {
    RECT rc{};
    UINT cmdId = 0;
    bool disabled = false;
    bool keepOpen = false;
    bool isQuick = false;
    bool isScale = false;
    int itemIndex = -1;
    int subIndex = -1;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void computeLayout(int screenX, int screenY, const RECT& workArea);
  void render();
  int hitTest(int x, int y) const;

  HWND hwnd_ = nullptr;
  bool open_ = false;
  bool executingCmd_ = false;
  float dpiScale_ = 1.0f;
  int winW_ = 260;
  int winH_ = 240;
  int cardX_ = 12;
  int cardY_ = 12;
  int cardW_ = 236;
  int cardH_ = 216;
  int posX_ = 0;
  int posY_ = 0;
  int hoveredHit_ = -1;
  bool hasAnchor_ = false;
  ui::PanelAnchor anchor_{};

  ModernMenuSpec spec_{};
  std::vector<HitRect> hits_;
  std::function<void(UINT)> onCommand_{};
  std::function<void()> onClosed_{};
  std::chrono::steady_clock::time_point openedAt_{};
};

// Crisp unified-SDF dark glass speech bubble popup anchored above Ponpon.
class SpeechBubbleWindow {
 public:
  SpeechBubbleWindow() = default;
  ~SpeechBubbleWindow();

  SpeechBubbleWindow(const SpeechBubbleWindow&) = delete;
  SpeechBubbleWindow& operator=(const SpeechBubbleWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd);
  void destroy();

  void show(
      const std::wstring& text,
      float anchorX,
      float anchorTopY,
      const RECT& workArea,
      float dpiScale,
      int durationMs = 3200);
  void showOrUpdateCountdown(
      const std::wstring& text,
      float progress01,
      float anchorX,
      float anchorTopY,
      const RECT& workArea,
      float dpiScale,
      std::function<void()> onSnooze,
      std::function<void()> onCancel);
  void hide();
  void tick(
      float anchorX,
      float anchorTopY,
      const RECT& workArea,
      float dpiScale);

  bool isVisible() const { return visible_; }
  bool isCountdownMode() const { return visible_ && countdownMode_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void setClickThrough(bool clickThrough);
  void render(float alpha, float yLiftPx);
  void renderCountdown();
  int hitTestCountdownBtn(int x, int y) const; // 0=none, 1=snooze, 2=cancel

  HWND hwnd_ = nullptr;
  bool visible_ = false;
  bool countdownMode_ = false;
  bool trackingMouse_ = false;
  std::wstring text_;
  float countdownProgress_ = 1.0f;
  float dpiScale_ = 1.0f;
  int width_ = 220;
  int height_ = 56;
  int lastX_ = 0;
  int lastY_ = 0;
  int lastLiftPx_ = 0;
  int hoveredBtn_ = 0;
  RECT rcSnooze_{};
  RECT rcCancel_{};
  std::function<void()> onSnooze_{};
  std::function<void()> onCancel_{};
  std::chrono::steady_clock::time_point shownAt_{};
  int durationMs_ = 3200;
  int lastAlphaByte_ = -1;
  int lastProgPermille_ = -1;
};

struct DrawerPanelCallbacks {
  std::function<void(size_t)> onOpenEntry;
  std::function<void(size_t)> onRevealEntry;
  std::function<void(size_t)> onRemoveEntry;
  std::function<void()> onClearMissing;
  std::function<void()> onResetPosition;
  std::function<void()> onHideDrawer;
  std::function<void(HDROP)> onDropFiles;
  std::function<void(size_t, bool)> onDragOutFinished;
  std::function<void()> onClosed;
  std::function<std::wstring(const std::string&)> utf8ToWide;
};

// Windows 11 Fluent dark glass floating File Drawer bubble window supporting:
// - Real outbound OLE drag-and-drop (CF_HDROP) straight onto Desktop / Explorer / apps
// - Inbound WM_DROPFILES onto the open panel
// - Click to open, [x] button to remove, Fluent right-click menu
// - Mouse-wheel scrolling & auto-close when clicking outside or pressing Escape
class FileDrawerPanelWindow {
 public:
  FileDrawerPanelWindow() = default;
  ~FileDrawerPanelWindow();

  FileDrawerPanelWindow(const FileDrawerPanelWindow&) = delete;
  FileDrawerPanelWindow& operator=(const FileDrawerPanelWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, FileDrawerController* controller, DrawerPanelCallbacks callbacks);
  void destroy();

  void openNear(
      const ui::PanelAnchor& anchor,
      float drawerX,
      float drawerY);
  void refresh(
      const ui::PanelAnchor& anchor,
      float drawerX,
      float drawerY);
  void close();
  bool isOpen() const { return open_; }
  bool isDraggingOut() const { return draggingOut_; }
  HWND hwnd() const { return hwnd_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void layoutAndPosition(
      const ui::PanelAnchor& anchor,
      float drawerX,
      float drawerY);
  void render();
  int hitTestRow(int x, int y) const;
  bool hitTestCloseButton(int x, int y) const;
  bool hitTestRowRemove(int x, int y, int row) const;
  bool hitTestFooterAction(int x, int y, int& outAction) const;
  void clampScroll();

  HWND hwnd_ = nullptr;
  HWND ownerHwnd_ = nullptr;
  FileDrawerController* controller_ = nullptr;
  DrawerPanelCallbacks cb_{};
  ModernMenuWindow rowMenu_{};

  bool open_ = false;
  bool draggingOut_ = false;
  bool rowPressed_ = false;
  int pressedRow_ = -1;
  POINT pressPt_{};
  int hoveredRow_ = -1;
  bool hoveredRowRemove_ = false;
  bool hoveredClose_ = false;
  int hoveredFooter_ = -1;
  int scrollPx_ = 0;

  float dpiScale_ = 1.0f;
  int winW_ = 340;
  int winH_ = 260;
  int tailOffset_ = 170;
  int cardX_ = 14;
  int cardY_ = 14;
  int cardW_ = 312;
  int cardH_ = 220;
  int listTop_ = 56;
  int listBottom_ = 180;
  int rowH_ = 50;
  int footerClearX0_ = 0;
  int footerClearX1_ = 0;
  int footerHideX0_ = 0;
  int footerHideX1_ = 0;
  int footerY0_ = 0;
  int footerY1_ = 0;
  bool hasMissing_ = false;
  bool dragOverHighlight_ = false;
  RECT lastWorkArea_{0, 0, 1280, 720};
  ui::PanelAnchor lastAnchor_{};
  float lastDrawerX_ = 480.0f;
  float lastDrawerY_ = 692.0f;
};

} // namespace ponpon
