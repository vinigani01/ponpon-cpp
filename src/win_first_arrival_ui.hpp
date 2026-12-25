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

#include "first_arrival.hpp"

namespace ponpon {

// Non-activating topmost warm cream speech bubble anchored above Ponpon during First Arrival.
class ArrivalBubbleWindow {
 public:
  ArrivalBubbleWindow() = default;
  ~ArrivalBubbleWindow();

  ArrivalBubbleWindow(const ArrivalBubbleWindow&) = delete;
  ArrivalBubbleWindow& operator=(const ArrivalBubbleWindow&) = delete;

  bool create(
      HINSTANCE hInstance,
      HWND ownerHwnd,
      std::function<void()> onDismiss,
      std::function<void(bool)> onHoverChange);
  void destroy();

  void syncAndTick(
      bool hasBubble,
      const FirstArrivalBubble& bubble,
      float anchorX,
      float anchorTopY,
      float anchorBottomY,
      const RECT& workArea,
      float dpiScale,
      bool allowed);

  void hide();
  bool isVisible() const { return visible_; }
  bool isHovered() const { return hovered_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render(float alpha);

  HWND hwnd_ = nullptr;
  std::function<void()> onDismiss_{};
  std::function<void(bool)> onHoverChange_{};
  bool visible_ = false;
  bool hovered_ = false;
  bool closeHovered_ = false;
  bool trackingMouse_ = false;
  bool tailOnTop_ = false;
  float tailOffsetX_ = 110.0f;
  float dpiScale_ = 1.0f;

  int winW_ = 248;
  int winH_ = 96;
  int cardX_ = 12;
  int cardY_ = 12;
  int cardW_ = 224;
  int cardH_ = 62;
  int posX_ = 0;
  int posY_ = 0;
  RECT rcClose_{};

  std::string currentId_;
  std::wstring currentText_;
  int fadeElapsedMs_ = 0;
  int lastAlphaByte_ = -1;
  std::chrono::steady_clock::time_point lastTick_{};
};

// Compact centered warm cream confirmation modal for Factory Reset.
class FactoryResetConfirmWindow {
 public:
  FactoryResetConfirmWindow() = default;
  ~FactoryResetConfirmWindow();

  FactoryResetConfirmWindow(const FactoryResetConfirmWindow&) = delete;
  FactoryResetConfirmWindow& operator=(const FactoryResetConfirmWindow&) = delete;

  bool create(
      HINSTANCE hInstance,
      HWND ownerHwnd,
      std::function<void()> onConfirm,
      std::function<void()> onCancel);
  void destroy();

  void openCentered(const RECT& workArea, float dpiScale);
  void close();
  bool isOpen() const { return open_; }
  HWND hwnd() const { return hwnd_; }

 private:
  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void render();

  HWND hwnd_ = nullptr;
  std::function<void()> onConfirm_{};
  std::function<void()> onCancel_{};
  bool open_ = false;
  bool trackingMouse_ = false;
  int hoveredId_ = 0; // 0=none, 1=close, 2=cancel, 3=reset
  float dpiScale_ = 1.0f;

  int winW_ = 380;
  int winH_ = 212;
  int cardX_ = 16;
  int cardY_ = 16;
  int cardW_ = 348;
  int cardH_ = 180;
  int posX_ = 0;
  int posY_ = 0;

  RECT rcClose_{};
  RECT rcCancel_{};
  RECT rcReset_{};
};

} // namespace ponpon
