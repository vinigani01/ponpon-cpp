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

#include "break_together.hpp"
#include "win_theme.hpp"

namespace ponpon {

struct BreakSignpostCallbacks {
  std::function<void()> onPrimaryClick;
  std::function<void()> onOpenSettings;
  std::function<void(float dxScreenPx)> onDragHorizontal;
};

// Miniature wooden signpost countdown timer matching the Electron version.
// Stationary on screen (anchored beside Ponpon, locked to floorY), draggable horizontally,
// and layered strictly behind the main overlay window (so it sits behind the file drawer).
class BreakSignpostWindow {
 public:
  BreakSignpostWindow() = default;
  ~BreakSignpostWindow();

  BreakSignpostWindow(const BreakSignpostWindow&) = delete;
  BreakSignpostWindow& operator=(const BreakSignpostWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND behindHwnd, BreakSignpostCallbacks callbacks);
  void destroy();

  void sync(
      const BreakEngineSnapshot& snap,
      const SignpostVisualState& anchor,
      int workLeft,
      int workTop,
      float dpiScale);

  // Render the wooden signpost into an internal premultiplied BGRA pixel buffer
  // for exact Z-order compositing inside Dx11Renderer (House -> Signpost -> Drawer -> Ponpon).
  void renderToBuffer(
      const BreakEngineSnapshot& snap,
      const SignpostVisualState& anchor,
      float dpiScale);
  void setHoverState(bool hoverBody, bool hoverGear);
  bool hitTestClientGear(float clientX, float clientY) const;
  bool hitTestClientBody(float clientX, float clientY) const;
  bool hitTestClientPost(float clientX, float clientY) const;

  const uint32_t* bgraPixels() const { return pixels_.empty() ? nullptr : pixels_.data(); }
  int bufferWidth() const { return winW_; }
  int bufferHeight() const { return winH_; }
  float clientX() const { return clientX_; }
  float clientY() const { return clientY_; }
  float bufferOpacity() const { return bufferOpacity_; }
  bool bufferVisible() const { return bufferVisible_; }
  uint64_t bufferVersion() const { return bufferVersion_; }

  HWND hwnd() const { return hwnd_; }
  bool isVisible() const { return shown_ || bufferVisible_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render(
      const BreakEngineSnapshot& snap,
      float alpha,
      int screenX,
      int screenY);
  void drawSignpostArt(
      void* dibPtr,
      const BreakEngineSnapshot& snap,
      float alpha);
  bool hitTestGear(int x, int y) const;
  bool hitTestBody(int x, int y) const;
  bool hitTestPost(int x, int y) const;

  HWND hwnd_ = nullptr;
  HWND behindHwnd_ = nullptr;
  BreakSignpostCallbacks cb_{};
  bool shown_ = false;
  bool hovered_ = false;
  bool hoveredGear_ = false;
  bool trackingMouse_ = false;
  bool dragCandidate_ = false;
  bool dragging_ = false;
  int dragStartScreenX_ = 0;
  int lastDragScreenX_ = 0;
  float dpiScale_ = 1.0f;

  int winW_ = 128;
  int winH_ = 218;
  int dialCx_ = 52;
  int dialCy_ = 50;
  int dialR_ = 22;
  int gearCx_ = 88;
  int gearCy_ = 50;
  int gearR_ = 12;

  std::vector<uint32_t> pixels_;
  float clientX_ = 0.0f;
  float clientY_ = 0.0f;
  float bufferOpacity_ = 0.0f;
  bool bufferVisible_ = false;
  uint64_t bufferVersion_ = 0;

  int lastX_ = -99999;
  int lastY_ = -99999;
  int lastAlphaByte_ = -1;
  int lastProgPermille_ = -1;
  BreakPhase lastPhase_ = BreakPhase::Idle;
  bool lastPaused_ = false;
  bool lastHovered_ = false;
  bool lastHoveredGear_ = false;
  std::string lastLabel_;
  BreakEngineSnapshot cachedSnap_{};
};

struct BreakSettingsCallbacks {
  std::function<void(const BreakTogetherConfig&, bool startFocusNow)> onSaveConfig;
  std::function<void()> onPause;
  std::function<void()> onResume;
  std::function<void()> onStartBreakNow;
  std::function<void()> onStartFocusNow;
  std::function<void()> onSkipPhase;
  std::function<void()> onEndSession;
  std::function<void()> onClosed;
};

// Compact Windows 11 dark-glass settings popup for Break Together.
class BreakSettingsWindow {
 public:
  BreakSettingsWindow() = default;
  ~BreakSettingsWindow();

  BreakSettingsWindow(const BreakSettingsWindow&) = delete;
  BreakSettingsWindow& operator=(const BreakSettingsWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, BreakSettingsCallbacks callbacks);
  void destroy();

  void openNear(
      const ui::PanelAnchor& anchor,
      const BreakEngineSnapshot& snap);
  void updateSnapshot(const BreakEngineSnapshot& snap);
  void close();
  bool isOpen() const { return open_; }
  HWND hwnd() const { return hwnd_; }

 private:
  struct HitItem {
    RECT rc{};
    int id = 0;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void computeLayout();
  void render();
  int hitTest(int x, int y) const;
  void onActivateControl(int id);

  HWND hwnd_ = nullptr;
  BreakSettingsCallbacks cb_{};
  bool open_ = false;
  float dpiScale_ = 1.0f;
  int winW_ = 408;
  int winH_ = 560;
  int cardX_ = 14;
  int cardY_ = 14;
  int cardW_ = 380;
  int cardH_ = 532;
  int posX_ = 0;
  int posY_ = 0;
  int hoveredId_ = -1;
  bool trackingMouse_ = false;
  RECT lastWorkArea_{0, 0, 1280, 720};
  ui::PanelAnchor anchor_{};
  std::chrono::steady_clock::time_point openedAt_{};

  BreakEngineSnapshot snap_{};
  BreakTogetherConfig draft_{};
  std::vector<HitItem> hits_;
  int lastTimeRenderSec_ = -1;
  BreakPhase lastRenderPhase_ = BreakPhase::Idle;
  bool lastRenderPaused_ = false;
};

struct BreakToastCallbacks {
  std::function<void()> onStartBreak;
  std::function<void()> onStartFocus;
  std::function<void()> onDismiss;
};

// Silent Windows 11 dark-glass notification toast (bottom-right above taskbar).
class BreakToastWindow {
 public:
  BreakToastWindow() = default;
  ~BreakToastWindow();

  BreakToastWindow(const BreakToastWindow&) = delete;
  BreakToastWindow& operator=(const BreakToastWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, BreakToastCallbacks callbacks);
  void destroy();

  void show(
      const BreakNotificationRecord& notif,
      const RECT& workArea,
      float dpiScale);
  void hide();
  void tick(const RECT& workArea, float dpiScale);
  bool isVisible() const { return visible_; }
  uint64_t shownSeqId() const { return shownSeqId_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render(float alpha);
  int hitTest(int x, int y) const;

  HWND hwnd_ = nullptr;
  BreakToastCallbacks cb_{};
  bool visible_ = false;
  bool trackingMouse_ = false;
  uint64_t shownSeqId_ = 0;
  BreakNotificationRecord notif_{};
  std::wstring titleW_;
  std::wstring messageW_;
  float dpiScale_ = 1.0f;
  int winW_ = 368;
  int winH_ = 148;
  int cardX_ = 14;
  int cardY_ = 14;
  int cardW_ = 340;
  int cardH_ = 120;
  int posX_ = 0;
  int posY_ = 0;
  int hoveredBtn_ = 0; // 0=none, 1=primary, 2=dismiss, 3=closeX
  RECT rcPrimary_{};
  RECT rcDismiss_{};
  RECT rcCloseX_{};
  std::chrono::steady_clock::time_point shownAt_{};
  int lastAlphaByte_ = -1;
};

// Lightweight click-through miniature open book & desk clock props for Study Buddy focus.
class StudyPropsWindow {
 public:
  StudyPropsWindow() = default;
  ~StudyPropsWindow();

  StudyPropsWindow(const StudyPropsWindow&) = delete;
  StudyPropsWindow& operator=(const StudyPropsWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd);
  void destroy();

  void sync(
      float amount,
      float pageFlip,
      float clockGlance,
      float petScreenX,
      float petFloorScreenY,
      float effScale,
      float dpiScale,
      float timeSec);

 private:
  void render(float alpha, float pageFlip, float clockGlance, float timeSec);

  HWND hwnd_ = nullptr;
  bool shown_ = false;
  float dpiScale_ = 1.0f;
  int winW_ = 136;
  int winH_ = 58;
  int lastX_ = -99999;
  int lastY_ = -99999;
  int lastAlphaByte_ = -1;
  int lastFlipStep_ = -1;
  int lastGlanceStep_ = -1;
  int lastSecTick_ = -1;
};

} // namespace ponpon
