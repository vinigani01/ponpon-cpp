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

#include "anti_distraction.hpp"
#include "win_theme.hpp"

namespace ponpon {

struct AntiDistractionPanelCallbacks {
  std::function<void(const AntiDistractionSettings&)> onUpdateSettings;
  std::function<bool(const std::string& domain, int limitSec, std::string& outErr)> onAddSite;
  std::function<void(const std::string& domain)> onRemoveSite;
  std::function<void(const std::string& domain)> onToggleSite;
  std::function<void(const std::string& domain, int extraSec)> onAddBonus;
  std::function<void()> onResetToday;
  std::function<void()> onTestNudge;
  std::function<void()> onStartPairing;
  std::function<void()> onDisconnectExtension;
  std::function<void()> onClosed;
};

// Compact Windows 11 warm dark-glass Anti-Distraction settings popup.
// Features companion browser extension pairing (one-time XXXX-XXXX code),
// multiples-of-5s countdown stepper, manual hour/minute daily limit inputs,
// and scrollable tracked-site list.
class AntiDistractionPanelWindow {
 public:
  AntiDistractionPanelWindow() = default;
  ~AntiDistractionPanelWindow();

  AntiDistractionPanelWindow(const AntiDistractionPanelWindow&) = delete;
  AntiDistractionPanelWindow& operator=(const AntiDistractionPanelWindow&) = delete;

  bool create(HINSTANCE hInstance, HWND ownerHwnd, AntiDistractionPanelCallbacks callbacks);
  void destroy();

  void openNear(
      const ui::PanelAnchor& anchor,
      const AntiDistractionSnapshot& snap);
  void updateSnapshot(const AntiDistractionSnapshot& snap);
  void close();

  bool isOpen() const { return open_; }
  HWND hwnd() const { return hwnd_; }

 private:
  struct HitItem {
    RECT rc{};
    int id = 0;
    int ruleIndex = -1;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void computeLayout();
  void render();
  int hitTest(int x, int y, int& outRuleIdx) const;
  void onActivate(int id, int ruleIdx);
  void submitNewSite();
  void pasteFromClipboard();
  void copyPairingCodeToClipboard();

  HWND hwnd_ = nullptr;
  AntiDistractionPanelCallbacks cb_{};
  bool open_ = false;
  float dpiScale_ = 1.0f;

  int winW_ = 456;
  int winH_ = 688;
  int cardX_ = 14;
  int cardY_ = 14;
  int cardW_ = 428;
  int cardH_ = 660;
  int posX_ = 0;
  int posY_ = 0;
  int hoveredId_ = -1;
  int hoveredRule_ = -1;
  bool trackingMouse_ = false;
  int focusedField_ = 0; // 0=domain, 1=hours, 2=minutes
  bool caretOn_ = true;
  int scrollIdx_ = 0;
  bool copiedFlash_ = false;

  std::wstring inputText_;
  std::wstring limitHoursText_ = L"0";
  std::wstring limitMinsText_ = L"30";
  std::wstring errorText_;
  AntiDistractionSnapshot snap_{};
  std::vector<HitItem> hits_;
  RECT lastWorkArea_{0, 0, 1280, 720};
  ui::PanelAnchor anchor_{};
  std::chrono::steady_clock::time_point openedAt_{};
  UINT_PTR caretTimerId_ = 1;
};

} // namespace ponpon
