#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <ole2.h>
#include <shellapi.h>
#include <winreg.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "anti_distraction.hpp"
#include "break_together.hpp"
#include "dx11_renderer.hpp"
#include "file_drawer.hpp"
#include "pet_state_machine.hpp"
#include "ponpon_config.hpp"
#include "ponpon_types.hpp"
#include "reminders.hpp"
#include "win_anti_distraction_ui.hpp"
#include "win_break_ui.hpp"
#include "win_extension_bridge.hpp"
#include "win_drawer_ui.hpp"
#include "win_reminders_ui.hpp"
#include "first_arrival.hpp"
#include "win_first_arrival_ui.hpp"

namespace {

constexpr wchar_t kWindowClassName[] = L"PonponNativeOverlayWindow";
constexpr wchar_t kMutexName[] = L"Local\\PonponNativeSingleInstance";
constexpr UINT kDwmCompositionChangedMsg = 0x031E;
constexpr UINT kAppSyncClickThroughMsg = WM_APP + 1;
constexpr UINT kAppTrayIconMsg = WM_APP + 2;
constexpr UINT kTrayIconId = 1u;
constexpr DWORD kCreateWaitableTimerHighRes = 0x00000002u;

enum MenuCommandId : UINT {
  kCmdFeedSeed = 1001,
  kCmdBallToggle = 1002,
  kCmdKickBall = 1003,
  kCmdZoomies = 1004,
  kCmdWakeOrNap = 1005,
  kCmdHideAtEdge = 1006,
  kCmdAlwaysUpright = 1007,
  kCmdResetPosition = 1008,
  kCmdScale075 = 1009,
  kCmdScale100 = 1010,
  kCmdScale125 = 1011,
  kCmdScale150 = 1012,
  kCmdToggleHouse = 1013,
  kCmdToggleDrawer = 1014,
  kCmdOpenDrawerMenu = 1015,
  kCmdBreakTogether = 1016,
  kCmdAntiDistraction = 1017,
  kCmdReminders = 1018,
  kCmdFactoryReset = 1019,
  kCmdMoreOptions = 1020,
  kCmdMenuBack = 1021,
  kCmdStartWithWindows = 1022,
  kCmdQuit = 1099,
};

enum DrawerMenuCommandId : UINT {
  kDrawerCmdOpenPanel = 2000,
  kDrawerCmdResetPos = 2002,
  kDrawerCmdHideDrawer = 2003,
};

struct AppState {
  HINSTANCE hInstance = nullptr;
  HWND hwnd = nullptr;
  HICON appIcon = nullptr;
  UINT taskbarCreatedMsg = 0;
  bool trayAdded = false;

  bool speechBubbleCreated = false;
  bool contextMenuCreated = false;
  bool studyPropsCreated = false;
  bool breakSettingsCreated = false;
  bool breakToastCreated = false;
  bool antiDistractionPanelCreated = false;
  bool remindersPanelCreated = false;
  bool reminderBubbleCreated = false;
  bool missedReminderBadgeCreated = false;
  bool arrivalBubbleCreated = false;
  bool factoryResetDialogCreated = false;
  bool drawerPanelCreated = false;

  ponpon::Dx11Renderer renderer;
  ponpon::PonponStateMachine pet;
  ponpon::FileDrawerController drawer;
  ponpon::SpeechBubbleWindow speechBubble;
  ponpon::FileDrawerPanelWindow drawerPanel;
  ponpon::ModernMenuWindow contextMenu;
  ponpon::BreakTogetherEngine breakEngine;
  ponpon::SignpostAnchorController signpostAnchor;
  ponpon::BreakSignpostWindow breakSignpost;
  ponpon::BreakSettingsWindow breakSettings;
  ponpon::BreakToastWindow breakToast;
  ponpon::StudyPropsWindow studyProps;
  ponpon::AntiDistractionEngine antiDistraction;
  ponpon::ExtensionBridge extensionBridge;
  ponpon::AntiDistractionPanelWindow antiDistractionPanel;
  ponpon::RemindersEngine reminders;
  ponpon::RemindersPanelWindow remindersPanel;
  ponpon::ReminderBubbleWindow reminderBubble;
  ponpon::MissedReminderBadgeWindow missedReminderBadge;
  ponpon::FirstArrivalController firstArrival;
  ponpon::FirstArrivalRecord firstArrivalRecord{};
  ponpon::ArrivalBubbleWindow arrivalBubble;
  ponpon::FactoryResetConfirmWindow factoryResetDialog;
  bool arrivalBubbleHovered = false;
  bool eatingBubbleDismissed = false;
  int64_t lastRemindersTickMs = 0;
  int64_t lastAntiDistractionSyncMs = 0;
  float antiDistractionSaveAccumSec = 0.0f;
  bool countdownWasActive = false;
  int64_t pendingImpactCloseTabId = -1;
  std::string pendingImpactCloseDomain;
  int64_t pendingImpactCloseDeadlineMs = 0;
  bool prevGlassImpactActive = false;
  ponpon::KickBallPhase prevKickPhase = ponpon::KickBallPhase::Idle;
  std::wstring lastTrayTip;
  float breakSaveAccumSec = 0.0f;
  int64_t lastBreakSyncMs = 0;
  ponpon::BreakPhase lastSyncedBreakPhase = ponpon::BreakPhase::Idle;
  size_t focusMsgIndex = 0;
  bool bubblePreferDrawer = false;
  float lastPanelDrawerX = -9999.0f;
  float lastPanelDrawerY = -9999.0f;
  bool petInitialized = false;
  bool startWithWindows = true;

  int workLeft = 0;
  int workTop = 0;
  int workWidth = 1280;
  int workHeight = 720;

  bool clickThrough = true;
  bool syncClickThroughPosted = false;
  bool draggingHouse = false;
  bool houseDragMoved = false;
  float houseDownX = 0.0f;
  float houseDownY = 0.0f;
  float houseDragOffsetX = 0.0f;
  bool hasCustomHouseNormX = false;
  float customHouseNormX = 0.72f;

  bool draggingDrawer = false;
  bool drawerDragMoved = false;
  float drawerDownX = 0.0f;
  float drawerDownY = 0.0f;
  float drawerDragOffsetX = 0.0f;
  float drawerDragOffsetY = 0.0f;
  bool hasCustomDrawerPos = false;
  float customDrawerNormX = 0.35f;
  float customDrawerNormY = 0.96f;

  bool draggingSignpost = false;
  bool signpostDragMoved = false;
  float signpostDownX = 0.0f;
  float signpostDownY = 0.0f;
  float signpostDragOffsetX = 0.0f;

  // FPS & GPU recovery telemetry
  float fpsAccumSec = 0.0f;
  int fpsFrames = 0;
  float measuredFps = 60.0f;
  int lastLoggedQuality = -1;
  int lastCursorScreenX = -99999;
  int lastCursorScreenY = -99999;
  std::chrono::steady_clock::time_point lastActiveInteraction = std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point lastRecoveryAttempt{};
  std::chrono::steady_clock::time_point lastTick = std::chrono::steady_clock::now();
};

AppState* g_app = nullptr;

void ensureSpeechBubbleWindow(AppState& app);
void ensureContextMenuWindow(AppState& app);
void ensureStudyPropsWindow(AppState& app);
void ensureBreakSettingsWindow(AppState& app);
void ensureBreakToastWindow(AppState& app);
void ensureAntiDistractionPanelWindow(AppState& app);
void ensureRemindersPanelWindow(AppState& app);
void ensureReminderBubbleWindow(AppState& app);
void ensureMissedReminderBadgeWindow(AppState& app);
void ensureArrivalBubbleWindow(AppState& app);
void ensureFactoryResetDialogWindow(AppState& app);
void ensureDrawerPanelWindow(AppState& app);

std::wstring getDataDirectory() {
  wchar_t buf[MAX_PATH] = {};
  DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
  std::wstring base;
  if (len > 0 && len < MAX_PATH) {
    base.assign(buf, len);
  } else {
    DWORD tempLen = GetTempPathW(MAX_PATH, buf);
    base = (tempLen > 0 && tempLen < MAX_PATH) ? std::wstring(buf, tempLen) : L".";
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) {
      base.pop_back();
    }
  }
  std::wstring dir = base + L"\\PonponNative";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

std::wstring getLogPath() {
  return getDataDirectory() + L"\\ponpon.log";
}

std::wstring getSettingsPath() {
  return getDataDirectory() + L"\\settings.ini";
}

std::wstring getDrawerDataPath() {
  return getDataDirectory() + L"\\file_drawer.txt";
}

std::wstring getBreakDataPath() {
  return getDataDirectory() + L"\\break_together.txt";
}

std::wstring getAntiDistractionDataPath() {
  return getDataDirectory() + L"\\anti_distraction.txt";
}

std::wstring getRemindersDataPath() {
  return getDataDirectory() + L"\\reminders-state.txt";
}

std::wstring getFirstArrivalDataPath() {
  return getDataDirectory() + L"\\first_arrival.txt";
}

int64_t currentEpochMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string wideToUtf8(const std::wstring& w) {
  if (w.empty()) return {};
  const int needed = WideCharToMultiByte(
      CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  if (needed <= 0) return {};
  std::string out(static_cast<size_t>(needed), '\0');
  WideCharToMultiByte(
      CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
  return out;
}

std::wstring utf8ToWide(const std::string& s) {
  if (s.empty()) return {};
  const int needed = MultiByteToWideChar(
      CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (needed <= 0) return {};
  std::wstring out(static_cast<size_t>(needed), L'\0');
  MultiByteToWideChar(
      CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
  return out;
}

int64_t currentUnixMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

void loadFileDrawer(AppState& app) {
  std::ifstream ifs(std::filesystem::path(getDrawerDataPath()), std::ios::binary);
  if (!ifs.is_open()) return;
  std::string data((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  if (data.size() > 512u * 1024u) return;
  app.drawer.loadFromText(data);
  for (size_t i = 0; i < app.drawer.count(); ++i) {
    const ponpon::FileDrawerEntry* e = app.drawer.entryAt(i);
    if (!e) continue;
    const std::wstring wp = utf8ToWide(e->pathUtf8);
    const DWORD attrs = wp.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(wp.c_str());
    app.drawer.setEntryAvailable(i, attrs != INVALID_FILE_ATTRIBUTES);
  }
}

void saveFileDrawer(const AppState& app) {
  const std::wstring finalPath = getDrawerDataPath();
  const std::wstring tempPath = finalPath + L".tmp";
  const std::string text = app.drawer.serializeToText();

  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;
  ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();

  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

void writeLogLine(const std::wstring& line) {
  static const std::wstring logPath = getLogPath();
  int utf8Len = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (utf8Len <= 1) return;
  std::string utf8(static_cast<size_t>(utf8Len - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, utf8.data(), utf8Len, nullptr, nullptr);

  std::ofstream ofs(std::filesystem::path(logPath), std::ios::app | std::ios::binary);
  if (ofs.is_open()) {
    ofs << utf8 << "\r\n";
  }
}

struct PersistedSettings {
  float scale = 1.0f;
  ponpon::PosePreference posePref = ponpon::PosePreference::Auto;
  bool hasHouseNormX = false;
  float houseNormX = 0.72f;
  bool houseVisible = true;
  bool drawerVisible = true;
  bool drawerManual = false;
  bool hasDrawerNormX = false;
  float drawerNormX = 0.35f;
  float drawerNormY = 0.96f;
  bool hasDrawerPos = false;
  bool startWithWindows = true;
};

PersistedSettings loadAppSettings() {
  PersistedSettings s;
  std::ifstream ifs(std::filesystem::path(getSettingsPath()), std::ios::binary);
  if (!ifs.is_open()) return s;

  std::string line;
  while (std::getline(ifs, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    if (line.empty() || line[0] == '[' || line[0] == '#' || line[0] == ';') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    const std::string val = line.substr(eq + 1);
    if (val.empty()) continue;

    if (key == "scale") {
      char* endPtr = nullptr;
      const float parsed = std::strtof(val.c_str(), &endPtr);
      if (endPtr != val.c_str() && std::isfinite(parsed)) {
        s.scale = ponpon::clampf(parsed, 0.75f, 1.50f);
      }
    } else if (key == "alwaysUpright") {
      s.posePref = (val == "1" || val == "true")
          ? ponpon::PosePreference::AlwaysUpright
          : ponpon::PosePreference::Auto;
    } else if (key == "houseNormX") {
      char* endPtr = nullptr;
      const float parsed = std::strtof(val.c_str(), &endPtr);
      if (endPtr != val.c_str() && std::isfinite(parsed)) {
        s.hasHouseNormX = true;
        s.houseNormX = ponpon::clampf(parsed, 0.04f, 0.96f);
      }
    } else if (key == "houseVisible") {
      s.houseVisible = !(val == "0" || val == "false");
    } else if (key == "drawerVisible") {
      s.drawerVisible = !(val == "0" || val == "false");
    } else if (key == "drawerManual") {
      s.drawerManual = (val == "1" || val == "true");
    } else if (key == "drawerNormX") {
      char* endPtr = nullptr;
      const float parsed = std::strtof(val.c_str(), &endPtr);
      if (endPtr != val.c_str() && std::isfinite(parsed)) {
        s.hasDrawerNormX = true;
        s.drawerNormX = ponpon::clampf(parsed, 0.03f, 0.97f);
      }
    } else if (key == "drawerNormY") {
      char* endPtr = nullptr;
      const float parsed = std::strtof(val.c_str(), &endPtr);
      if (endPtr != val.c_str() && std::isfinite(parsed)) {
        s.drawerNormY = ponpon::clampf(parsed, 0.10f, 1.0f);
      }
    } else if (key == "startWithWindows") {
      s.startWithWindows = !(val == "0" || val == "false");
    }
  }
  s.hasDrawerPos = s.drawerManual && s.hasDrawerNormX;
  return s;
}

bool syncWindowsStartupSetting(bool enabled) {
  static constexpr const wchar_t* kRunSubkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
  static constexpr const wchar_t* kRunValueName = L"PonponNative";

  HKEY hKey = nullptr;
  const LONG openRes = RegCreateKeyExW(
      HKEY_CURRENT_USER,
      kRunSubkey,
      0,
      nullptr,
      REG_OPTION_NON_VOLATILE,
      KEY_SET_VALUE,
      nullptr,
      &hKey,
      nullptr);
  if (openRes != ERROR_SUCCESS || !hKey) {
    return false;
  }

  bool ok = false;
  if (enabled) {
    std::wstring exePath(MAX_PATH, L'\0');
    while (true) {
      const DWORD len = GetModuleFileNameW(nullptr, exePath.data(), static_cast<DWORD>(exePath.size()));
      if (len == 0) {
        exePath.clear();
        break;
      }
      if (len < exePath.size() - 1) {
        exePath.resize(len);
        break;
      }
      if (exePath.size() >= 32768) {
        exePath.clear();
        break;
      }
      exePath.resize(exePath.size() * 2);
    }
    if (!exePath.empty()) {
      const std::wstring cmd = L"\"" + exePath + L"\"";
      const DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
      ok = (RegSetValueExW(
                hKey,
                kRunValueName,
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(cmd.c_str()),
                bytes) == ERROR_SUCCESS);
    }
  } else {
    const LONG delRes = RegDeleteValueW(hKey, kRunValueName);
    ok = (delRes == ERROR_SUCCESS || delRes == ERROR_FILE_NOT_FOUND);
  }

  RegCloseKey(hKey);
  return ok;
}

void saveAppSettings(const AppState& app) {
  if (!app.petInitialized || app.workWidth <= 0 || app.workHeight <= 0) return;

  const std::wstring finalPath = getSettingsPath();
  const std::wstring tempPath = finalPath + L".tmp";

  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;

  const float houseNormX = app.hasCustomHouseNormX
      ? app.customHouseNormX
      : ponpon::clampf(app.pet.houseX() / static_cast<float>(app.workWidth), 0.04f, 0.96f);

  char buf[448] = {};
  std::snprintf(
      buf,
      sizeof(buf),
      "[Settings]\r\nscale=%.2f\r\nalwaysUpright=%d\r\nhouseNormX=%.5f\r\nhouseVisible=%d\r\n"
      "drawerVisible=%d\r\ndrawerManual=%d\r\ndrawerNormX=%.5f\r\ndrawerNormY=%.5f\r\n"
      "startWithWindows=%d\r\n",
      static_cast<double>(ponpon::clampf(app.pet.scale(), 0.75f, 1.50f)),
      (app.pet.posePreference() == ponpon::PosePreference::AlwaysUpright) ? 1 : 0,
      static_cast<double>(houseNormX),
      app.pet.isHouseVisible() ? 1 : 0,
      app.drawer.isDesiredVisible() ? 1 : 0,
      app.hasCustomDrawerPos ? 1 : 0,
      static_cast<double>(app.hasCustomDrawerPos
                              ? app.customDrawerNormX
                              : ponpon::clampf(app.drawer.x() / static_cast<float>(app.workWidth), 0.03f, 0.97f)),
      static_cast<double>(app.hasCustomDrawerPos
                              ? app.customDrawerNormY
                              : ponpon::clampf(app.drawer.y() / static_cast<float>(app.workHeight), 0.10f, 1.0f)),
      app.startWithWindows ? 1 : 0);
  ofs << buf;
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();

  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

void addTrayIcon(AppState& app) {
  if (!app.hwnd || app.trayAdded) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = app.hwnd;
  nid.uID = kTrayIconId;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = kAppTrayIconMsg;
  nid.hIcon = app.appIcon ? app.appIcon : LoadIconW(nullptr, IDI_APPLICATION);
  _snwprintf_s(nid.szTip, std::size(nid.szTip), static_cast<size_t>(-1), L"Ponpon Native");
  if (Shell_NotifyIconW(NIM_ADD, &nid)) {
    app.trayAdded = true;
  }
}

void removeTrayIcon(AppState& app) {
  if (!app.hwnd || !app.trayAdded) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = app.hwnd;
  nid.uID = kTrayIconId;
  Shell_NotifyIconW(NIM_DELETE, &nid);
  app.trayAdded = false;
  app.lastTrayTip.clear();
}

void saveBreakTogether(const AppState& app) {
  const std::wstring finalPath = getBreakDataPath();
  const std::wstring tempPath = finalPath + L".tmp";
  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;
  ofs << app.breakEngine.serializeToText(currentEpochMs());
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();
  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

void loadBreakTogether(AppState& app) {
  std::ifstream ifs(std::filesystem::path(getBreakDataPath()), std::ios::binary);
  if (!ifs.is_open()) return;
  const std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  if (!content.empty()) {
    app.breakEngine.loadFromText(content, currentEpochMs());
  }
}

void saveAntiDistraction(const AppState& app) {
  const std::wstring finalPath = getAntiDistractionDataPath();
  const std::wstring tempPath = finalPath + L".tmp";
  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;
  ofs << app.antiDistraction.serializeToText();
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();
  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

ponpon::AntiDistractionSnapshot enrichAntiDistractionSnapshot(AppState& app, int64_t nowMs) {
  ponpon::AntiDistractionSnapshot snap = app.antiDistraction.getSnapshot(nowMs);
  const ponpon::ExtensionBridgeStatus st = app.extensionBridge.getStatus(nowMs);
  snap.extensionPaired = st.paired;
  snap.extensionConnected = st.connected;
  snap.bridgePort = st.port;
  snap.pairingCode = st.pairingCode;
  snap.pairingExpiresAtMs = st.pairingExpiresAtMs;
  if (!st.browserName.empty()) snap.activeBrowserName = st.browserName;
  if (st.authChanged) {
    app.antiDistraction.setBridgeAuth(st.bridgeToken, st.pairedExtensionId);
    saveAntiDistraction(app);
  }
  return snap;
}

void loadAntiDistraction(AppState& app) {
  std::ifstream ifs(std::filesystem::path(getAntiDistractionDataPath()), std::ios::binary);
  if (ifs.is_open()) {
    const std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (!content.empty()) {
      app.antiDistraction.loadFromText(content, currentEpochMs());
    }
  }
  const auto snap = app.antiDistraction.getSnapshot(currentEpochMs());
  app.extensionBridge.setEnabled(snap.settings.enabled);
}

float queryWindowDpiScale(HWND hwnd);

ponpon::ui::PanelAnchor makePanelAnchor(const AppState& app) {
  const ponpon::SceneSnapshot& s = app.pet.snapshot();
  const float effScale = s.scale * std::max(1.0f, s.dpiScale);
  ponpon::ui::PanelAnchor a{};
  a.ponponCenterX = static_cast<int>(std::lround(static_cast<float>(app.workLeft) + s.x));
  a.ponponTopY = static_cast<int>(std::lround(static_cast<float>(app.workTop) + s.y - 126.0f * effScale));
  a.workLeft = app.workLeft;
  a.workTop = app.workTop;
  a.workRight = app.workLeft + app.workWidth;
  a.workBottom = app.workTop + app.workHeight;
  a.dpiScale = queryWindowDpiScale(app.hwnd);
  return a;
}

void openAntiDistractionPanel(
    AppState& app,
    int /*screenX*/,
    int /*screenY*/,
    const ponpon::ui::PanelAnchor* anchorOverride = nullptr) {
  const auto snap = enrichAntiDistractionSnapshot(app, currentEpochMs());
  ensureAntiDistractionPanelWindow(app);
  app.antiDistractionPanel.openNear(anchorOverride ? *anchorOverride : makePanelAnchor(app), snap);
}

void saveReminders(const AppState& app) {
  const std::wstring finalPath = getRemindersDataPath();
  const std::wstring tempPath = finalPath + L".tmp";
  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;
  ofs << app.reminders.serialize();
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();
  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

void loadReminders(AppState& app) {
  std::ifstream ifs(std::filesystem::path(getRemindersDataPath()), std::ios::binary);
  if (!ifs.is_open()) return;
  const std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  if (content.empty()) return;
  bool changed = false;
  app.reminders.deserialize(content, currentEpochMs(), changed);
  if (changed) {
    saveReminders(app);
  }
}

void saveFirstArrival(const AppState& app) {
  const std::wstring finalPath = getFirstArrivalDataPath();
  const std::wstring tempPath = finalPath + L".tmp";
  const std::string text = ponpon::serializeFirstArrivalRecord(app.firstArrivalRecord);
  std::ofstream ofs(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) return;
  ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
  ofs.flush();
  const bool ok = ofs.good();
  ofs.close();
  if (ok) {
    MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else {
    DeleteFileW(tempPath.c_str());
  }
}

bool hasLegacyUserFootprint() {
  const std::wstring paths[] = {
      getSettingsPath(),
      getDrawerDataPath(),
      getBreakDataPath(),
      getAntiDistractionDataPath(),
      getRemindersDataPath(),
  };
  for (const auto& p : paths) {
    if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) {
      return true;
    }
  }
  return false;
}

void loadFirstArrival(AppState& app) {
  const int64_t nowMs = currentEpochMs();
  std::ifstream ifs(std::filesystem::path(getFirstArrivalDataPath()), std::ios::binary);
  if (ifs.is_open()) {
    const std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ponpon::FirstArrivalRecord parsed{};
    if (!content.empty() && ponpon::deserializeFirstArrivalRecord(content, nowMs, parsed)) {
      app.firstArrivalRecord = std::move(parsed);
    } else {
      app.firstArrivalRecord = ponpon::makeCompletedFirstArrivalRecord(nowMs, "corrupt-state-failsafe");
      saveFirstArrival(app);
    }
  } else {
    if (hasLegacyUserFootprint()) {
      app.firstArrivalRecord = ponpon::makeCompletedFirstArrivalRecord(nowMs, "existing-user-migration");
    } else {
      app.firstArrivalRecord = ponpon::makeFreshFirstArrivalRecord(nowMs, "fresh-install");
    }
    saveFirstArrival(app);
  }
  app.arrivalBubbleHovered = false;
  app.firstArrival.hydrate(app.firstArrivalRecord);
}

void applyFirstArrivalPatches(AppState& app, const std::vector<ponpon::FirstArrivalProgressPatch>& patches, int64_t nowMs) {
  bool changed = false;
  for (const auto& patch : patches) {
    if (ponpon::applyFirstArrivalPatch(app.firstArrivalRecord, patch, nowMs)) {
      changed = true;
    }
  }
  if (changed) {
    saveFirstArrival(app);
  }
}

void sendSilentDesktopNotification(AppState& app, const std::string& titleUtf8, const std::string& bodyUtf8) {
  if (!app.hwnd || !app.trayAdded) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = app.hwnd;
  nid.uID = kTrayIconId;
  nid.uFlags = NIF_INFO;
  nid.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
  const std::wstring tW = utf8ToWide(titleUtf8);
  const std::wstring bW = utf8ToWide(bodyUtf8);
  _snwprintf_s(nid.szInfoTitle, std::size(nid.szInfoTitle), static_cast<size_t>(-1), L"%ls", tW.c_str());
  _snwprintf_s(nid.szInfo, std::size(nid.szInfo), static_cast<size_t>(-1), L"%ls", bW.c_str());
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void openRemindersPanel(
    AppState& app,
    int /*screenX*/,
    int /*screenY*/,
    const ponpon::ui::PanelAnchor* anchorOverride = nullptr) {
  ensureRemindersPanelWindow(app);
  app.remindersPanel.openNear(anchorOverride ? *anchorOverride : makePanelAnchor(app), app.reminders.snapshot());
}

void updateTrayTooltip(AppState& app, const ponpon::BreakEngineSnapshot& bSnap) {
  if (!app.hwnd || !app.trayAdded) return;
  wchar_t tip[128] = {};
  if (bSnap.active && bSnap.phase != ponpon::BreakPhase::Idle) {
    const std::wstring phaseW = utf8ToWide(ponpon::breakPhaseShortLabel(bSnap.phase));
    const std::wstring timeW = utf8ToWide(bSnap.formattedTime);
    _snwprintf_s(
        tip,
        std::size(tip),
        static_cast<size_t>(-1),
        L"Ponpon \u2014 Break Together (%ls%ls \u00B7 %ls)",
        phaseW.c_str(),
        bSnap.paused ? L" Paused" : L"",
        timeW.c_str());
  } else {
    _snwprintf_s(tip, std::size(tip), static_cast<size_t>(-1), L"Ponpon Native");
  }
  if (app.lastTrayTip == tip) return;
  app.lastTrayTip = tip;

  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = app.hwnd;
  nid.uID = kTrayIconId;
  nid.uFlags = NIF_TIP;
  _snwprintf_s(nid.szTip, std::size(nid.szTip), static_cast<size_t>(-1), L"%ls", tip);
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void openBreakSettings(
    AppState& app,
    int /*screenX*/,
    int /*screenY*/,
    const ponpon::ui::PanelAnchor* anchorOverride = nullptr) {
  const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.syncNow(currentEpochMs(), ponpon::BreakSyncReason::Normal);
  ensureBreakSettingsWindow(app);
  app.breakSettings.openNear(anchorOverride ? *anchorOverride : makePanelAnchor(app), bSnap);
}

void syncBreakTogetherVisuals(AppState& app, const ponpon::BreakEngineSnapshot& bSnap, bool immediate = false) {
  const ponpon::SceneSnapshot& s = app.pet.snapshot();
  const float effScale = s.scale * std::max(1.0f, s.dpiScale);
  const bool wantSignpost = bSnap.active && bSnap.phase != ponpon::BreakPhase::Idle && bSnap.config.showSignpost;
  app.signpostAnchor.setDesiredVisible(
      wantSignpost,
      s.x,
      s.floorY,
      static_cast<float>(app.workWidth),
      static_cast<float>(app.workHeight),
      effScale,
      s.house.x,
      s.house.visible,
      app.drawer.x(),
      app.drawer.visible() && app.drawer.isDesiredVisible(),
      immediate);
  app.pet.setBreakTogetherState(
      bSnap.active,
      bSnap.phase,
      bSnap.paused,
      bSnap.config.personality,
      bSnap.config.enableBreakActivities);
  updateTrayTooltip(app, bSnap);
  if (app.breakSettings.isOpen()) {
    app.breakSettings.updateSnapshot(bSnap);
  }
  const RECT wa{app.workLeft, app.workTop, app.workLeft + app.workWidth, app.workTop + app.workHeight};
  const float dpi = queryWindowDpiScale(app.hwnd);
  if (bSnap.hasPendingNotification) {
    if (!app.breakToast.isVisible() || app.breakToast.shownSeqId() != bSnap.pendingNotification.seqId) {
      ensureBreakToastWindow(app);
      app.breakToast.show(bSnap.pendingNotification, wa, dpi);
    }
  } else if (app.breakToast.isVisible()) {
    app.breakToast.hide();
  }
}

RECT queryPrimaryWorkArea() {
  HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  if (mon && GetMonitorInfoW(mon, &mi)) {
    return mi.rcWork;
  }

  RECT r{0, 0, 1280, 720};
  if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0)) {
    r.left = 0;
    r.top = 0;
    r.right = GetSystemMetrics(SM_CXSCREEN);
    r.bottom = GetSystemMetrics(SM_CYSCREEN);
  }
  return r;
}

float queryWindowDpiScale(HWND hwnd) {
  using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
  static auto pGetDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
      reinterpret_cast<std::uintptr_t>(
          GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
  if (pGetDpiForWindow && hwnd) {
    const UINT dpi = pGetDpiForWindow(hwnd);
    if (dpi >= 96u) {
      return static_cast<float>(dpi) / 96.0f;
    }
  }
  HDC hdc = GetDC(hwnd);
  int logPixelsX = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
  if (hdc) ReleaseDC(hwnd, hdc);
  return std::max(1.0f, static_cast<float>(logPixelsX) / 96.0f);
}

bool hitTestPet(const ponpon::SceneSnapshot& snap, float cx, float cy) {
  if (!snap.visible) return false;
  const float s = snap.scale * std::max(1.0f, snap.dpiScale);
  const float dx = (cx - snap.x) / (68.0f * s);
  const float dy = (cy - (snap.y - 62.0f * s)) / (72.0f * s);
  return (dx * dx + dy * dy) <= 1.0f;
}

bool hitTestHouse(const ponpon::SceneSnapshot& snap, float cx, float cy) {
  if (!snap.house.visible) return false;
  const float s = snap.scale * std::max(1.0f, snap.dpiScale);
  const float hs = s * ponpon::kHouseDepthScale;
  const float houseBaseY = snap.house.y - ponpon::kHouseDepthOffsetY * s;
  const float dx = (cx - snap.house.x) / (64.0f * hs);
  const float dy = (cy - (houseBaseY - 62.0f * hs)) / (68.0f * hs);
  return (dx * dx + dy * dy) <= 1.0f;
}

bool hitTestDrawer(const AppState& app, const ponpon::SceneSnapshot& snap, float cx, float cy) {
  const ponpon::DrawerVisualState& ds = app.drawer.state();
  if (!ds.visible || !app.drawer.isDesiredVisible() || ds.opacity <= 0.25f ||
      ds.repositionPhase == ponpon::DrawerRepositionPhase::FadingOut) {
    return false;
  }
  const float s = snap.scale * std::max(1.0f, snap.dpiScale);
  const float dx = (cx - ds.x) / (36.0f * s);
  const float dy = (cy - (ds.y - 28.0f * s)) / (38.0f * s);
  return (dx * dx + dy * dy) <= 1.0f;
}

bool hitTestSignpost(const AppState& app, float cx, float cy) {
  return app.breakSignpost.hitTestClientGear(cx, cy) ||
         app.breakSignpost.hitTestClientBody(cx, cy) ||
         app.breakSignpost.hitTestClientPost(cx, cy);
}

void triggerSignpostPrimaryClick(AppState& app) {
  const int64_t nowMs = currentEpochMs();
  const ponpon::BreakEngineSnapshot cur = app.breakEngine.syncNow(nowMs, ponpon::BreakSyncReason::Normal);
  if (cur.phase == ponpon::BreakPhase::Idle) {
    app.breakEngine.startFocus(nowMs, false);
  } else if (cur.phase == ponpon::BreakPhase::FocusComplete) {
    app.breakEngine.startBreak(nowMs, false, ponpon::BreakSyncReason::Normal);
  } else if (cur.phase == ponpon::BreakPhase::BreakComplete) {
    app.breakEngine.startFocus(nowMs, true);
  } else if (cur.paused) {
    app.breakEngine.resume(nowMs);
  } else {
    app.breakEngine.pause(nowMs);
  }
  const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
  app.lastSyncedBreakPhase = next.phase;
  saveBreakTogether(app);
  syncBreakTogetherVisuals(app, next, false);
}

bool hitTestAnyInteractive(const AppState& app, float cx, float cy) {
  const ponpon::SceneSnapshot& snap = app.pet.snapshot();
  return app.pet.isDraggingAny() || app.draggingHouse || app.draggingDrawer || app.draggingSignpost ||
         app.pet.hitTestSeed(cx, cy) || hitTestPet(snap, cx, cy) ||
         app.pet.hitTestBall(cx, cy) || hitTestDrawer(app, snap, cx, cy) ||
         hitTestSignpost(app, cx, cy) || hitTestHouse(snap, cx, cy);
}

void updateClickThrough(AppState& app, bool shouldBeClickThrough) {
  if (app.clickThrough == shouldBeClickThrough || !app.hwnd) return;
  app.clickThrough = shouldBeClickThrough;
  LONG_PTR exStyle = GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE);
  if (shouldBeClickThrough) {
    // Win32 requires WS_EX_LAYERED alongside WS_EX_TRANSPARENT for cross-process click-through
    exStyle |= (WS_EX_LAYERED | WS_EX_TRANSPARENT);
  } else {
    exStyle &= ~(WS_EX_TRANSPARENT | WS_EX_LAYERED);
  }
  SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, exStyle);
  SetWindowPos(
      app.hwnd,
      nullptr,
      0,
      0,
      0,
      0,
      SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void refreshClickThroughFromCursor(AppState& app) {
  POINT pt{};
  if (!GetCursorPos(&pt)) return;
  const float cursorX = static_cast<float>(pt.x - app.workLeft);
  const float cursorY = static_cast<float>(pt.y - app.workTop);
  const bool overEntity = hitTestAnyInteractive(app, cursorX, cursorY);
  updateClickThrough(app, !overEntity);
}

void syncOverlayBounds(AppState& app) {
  const RECT wa = queryPrimaryWorkArea();
  app.workLeft = wa.left;
  app.workTop = wa.top;
  app.workWidth = std::clamp<int>(wa.right - wa.left, 320, 16384);
  app.workHeight = std::clamp<int>(wa.bottom - wa.top, 240, 16384);
  const float dpiScale = queryWindowDpiScale(app.hwnd);

  if (app.hwnd) {
    SetWindowPos(
        app.hwnd,
        HWND_TOPMOST,
        app.workLeft,
        app.workTop,
        app.workWidth,
        app.workHeight,
        SWP_NOACTIVATE);
    app.renderer.resize(app.workWidth, app.workHeight);
  }

  if (!app.petInitialized) {
    app.pet.initialize(
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        dpiScale);
    app.petInitialized = true;
  } else {
    app.pet.resize(
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        dpiScale);
    if (app.hasCustomHouseNormX) {
      app.pet.setHouseX(app.customHouseNormX * static_cast<float>(app.workWidth));
    }
    if (app.hasCustomDrawerPos) {
      const ponpon::SceneSnapshot& s = app.pet.snapshot();
      app.drawer.setManualPosition(
          app.customDrawerNormX * static_cast<float>(app.workWidth),
          app.customDrawerNormY * static_cast<float>(app.workHeight),
          static_cast<float>(app.workWidth),
          static_cast<float>(app.workHeight),
          s.floorY,
          s.scale * std::max(1.0f, s.dpiScale));
    }
    const ponpon::SceneSnapshot& s2 = app.pet.snapshot();
    app.signpostAnchor.onResize(
        s2.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        s2.scale * std::max(1.0f, s2.dpiScale));
  }
}

void refreshDrawerAvailability(AppState& app) {
  for (size_t i = 0; i < app.drawer.count(); ++i) {
    const ponpon::FileDrawerEntry* e = app.drawer.entryAt(i);
    if (!e) continue;
    const std::wstring wp = utf8ToWide(e->pathUtf8);
    const DWORD attrs = wp.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(wp.c_str());
    app.drawer.setEntryAvailable(i, attrs != INVALID_FILE_ATTRIBUTES);
  }
}

void computeBubbleAnchor(const AppState& app, bool preferDrawer, float& outX, float& outTopY) {
  const ponpon::SceneSnapshot& s = app.pet.snapshot();
  const float effScale = s.scale * std::max(1.0f, s.dpiScale);
  if (preferDrawer && app.drawer.visible() && app.drawer.isDesiredVisible()) {
    outX = static_cast<float>(app.workLeft) + app.drawer.x();
    outTopY = static_cast<float>(app.workTop) + app.drawer.y() - 68.0f * effScale;
  } else {
    outX = static_cast<float>(app.workLeft) + s.x;
    outTopY = static_cast<float>(app.workTop) + s.y - 126.0f * effScale;
  }
}

void showSpeechBubble(AppState& app, const std::wstring& msg, bool preferDrawer, int durationMs = 3400) {
  app.bubblePreferDrawer = preferDrawer;
  float ax = 0.0f;
  float ay = 0.0f;
  computeBubbleAnchor(app, preferDrawer, ax, ay);
  const RECT wa{app.workLeft, app.workTop, app.workLeft + app.workWidth, app.workTop + app.workHeight};
  ensureSpeechBubbleWindow(app);
  app.speechBubble.show(msg, ax, ay, wa, queryWindowDpiScale(app.hwnd), durationMs);
}

bool isInBreakFocusPhase(const AppState& app) {
  const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.getSnapshot(currentEpochMs());
  return bSnap.active && bSnap.phase == ponpon::BreakPhase::Focus;
}

void showFocusBusyMessage(AppState& app) {
  static constexpr const wchar_t* kFocusMessages[] = {
      L"I need to focus!",
      L"Hey, don't distract me!",
      L"Shh... study time!",
      L"Wait for our break, okay?",
      L"No distractions yet~",
  };
  constexpr size_t kCount = std::size(kFocusMessages);
  const wchar_t* msg = kFocusMessages[app.focusMsgIndex % kCount];
  app.focusMsgIndex = (app.focusMsgIndex + 1) % kCount;
  showSpeechBubble(app, msg, false, 2800);
}

void syncCountdownSpeechBubble(AppState& app, const ponpon::AntiDistractionSnapshot& adSnap) {
  const RECT wa{app.workLeft, app.workTop, app.workLeft + app.workWidth, app.workTop + app.workHeight};
  const float dpi = queryWindowDpiScale(app.hwnd);
  if (adSnap.countdown.active) {
    app.countdownWasActive = true;
    app.bubblePreferDrawer = false;
    float ax = 0.0f;
    float ay = 0.0f;
    computeBubbleAnchor(app, false, ax, ay);
    wchar_t buf[160] = {};
    const std::wstring domW = utf8ToWide(adSnap.countdown.domain);
    _snwprintf_s(
        buf,
        std::size(buf),
        static_cast<size_t>(-1),
        adSnap.countdown.isTest ? L"Test: closing %ls in %ds" : L"Closing %ls in %ds",
        domW.c_str(),
        std::max(1, adSnap.countdown.remainingSec));
    ensureSpeechBubbleWindow(app);
    app.speechBubble.showOrUpdateCountdown(
        buf,
        adSnap.countdown.progress01,
        ax,
        ay,
        wa,
        dpi,
        [&app]() {
          app.pendingImpactCloseTabId = -1;
          app.pendingImpactCloseDomain.clear();
          app.pendingImpactCloseDeadlineMs = 0;
          const auto ev = app.antiDistraction.snoozeCountdown(60, currentEpochMs());
          saveAntiDistraction(app);
          if (ev.showSpeechMessage) {
            showSpeechBubble(app, utf8ToWide(ev.speechMessage), false, 2800);
          } else {
            app.speechBubble.hide();
          }
          app.countdownWasActive = false;
          if (app.antiDistractionPanel.isOpen()) {
            app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
          }
        },
        [&app]() {
          app.pendingImpactCloseTabId = -1;
          app.pendingImpactCloseDomain.clear();
          app.pendingImpactCloseDeadlineMs = 0;
          const auto ev = app.antiDistraction.cancelCountdown(currentEpochMs());
          saveAntiDistraction(app);
          if (ev.showSpeechMessage) {
            showSpeechBubble(app, utf8ToWide(ev.speechMessage), false, 2800);
          } else {
            app.speechBubble.hide();
          }
          app.countdownWasActive = false;
          if (app.antiDistractionPanel.isOpen()) {
            app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
          }
        });
  } else if (app.countdownWasActive) {
    app.countdownWasActive = false;
    if (app.speechBubble.isCountdownMode()) {
      app.speechBubble.hide();
    }
  }
}

void applyAntiDistractionEvents(AppState& app, const ponpon::AntiDistractionEvents& ev, int64_t nowMs) {
  if (ev.triggerKickBall) {
    app.pet.commandKickBall();
  }
  if (ev.requestCloseTab && ev.closeTabId >= 0 && !ev.closeDomain.empty()) {
    const auto kp = app.pet.kickBallPhase();
    const bool ballInFlightToGlass =
        kp == ponpon::KickBallPhase::CornerEnter ||
        kp == ponpon::KickBallPhase::NoticeAndApproach ||
        kp == ponpon::KickBallPhase::PrepareStance ||
        kp == ponpon::KickBallPhase::KickWindup ||
        kp == ponpon::KickBallPhase::KickStrike ||
        kp == ponpon::KickBallPhase::KickFollowThrough ||
        kp == ponpon::KickBallPhase::FlyToScreen;
    if (ballInFlightToGlass) {
      // Hold the close request until the exact frame the ball hits the glass.
      app.pendingImpactCloseTabId = ev.closeTabId;
      app.pendingImpactCloseDomain = ev.closeDomain;
      app.pendingImpactCloseDeadlineMs = nowMs + 4500;
    } else {
      app.extensionBridge.queueCloseTab(ev.closeTabId, ev.closeDomain);
    }
  }
  if (ev.stateChanged) {
    saveAntiDistraction(app);
  }
  const auto snap = enrichAntiDistractionSnapshot(app, nowMs);
  if (snap.countdown.active) {
    syncCountdownSpeechBubble(app, snap);
  } else if (app.pendingImpactCloseTabId < 0) {
    if (app.countdownWasActive && app.speechBubble.isCountdownMode()) {
      app.countdownWasActive = false;
      app.speechBubble.hide();
    }
    if (ev.showSpeechMessage && !ev.speechMessage.empty()) {
      showSpeechBubble(app, utf8ToWide(ev.speechMessage), false, 3600);
    }
  }
  if (app.antiDistractionPanel.isOpen()) {
    app.antiDistractionPanel.updateSnapshot(snap);
  }
}

void hideDrawerSmoothlyIfEmpty(AppState& app) {
  if (app.drawer.count() == 0 && app.drawer.isDesiredVisible()) {
    const ponpon::SceneSnapshot& s = app.pet.snapshot();
    app.drawer.setVisible(
        false,
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        s.scale * std::max(1.0f, s.dpiScale),
        s.house.x,
        s.house.visible,
        false);
    saveAppSettings(app);
  }
}

void openDrawerPanel(AppState& app, const ponpon::ui::PanelAnchor* anchorOverride = nullptr) {
  if (app.drawerPanel.isOpen()) {
    app.drawerPanel.close();
    return;
  }
  refreshDrawerAvailability(app);
  const ponpon::SceneSnapshot& s = app.pet.snapshot();
  const float dpi = queryWindowDpiScale(app.hwnd);
  const float effScale = s.scale * std::max(1.0f, s.dpiScale);
  if (!app.drawer.isDesiredVisible()) {
    app.drawer.setVisible(
        true,
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        effScale,
        s.house.x,
        s.house.visible,
        false);
  }
  const float drawerScreenX = static_cast<float>(app.workLeft) + app.drawer.x();
  const float drawerScreenY =
      static_cast<float>(app.workTop) + app.drawer.y() - std::max(0.0f, 52.0f * (effScale - dpi));
  app.speechBubble.hide();
  app.lastPanelDrawerX = app.drawer.x();
  app.lastPanelDrawerY = app.drawer.y();
  ensureDrawerPanelWindow(app);
  app.drawerPanel.openNear(
      anchorOverride ? *anchorOverride : makePanelAnchor(app),
      drawerScreenX,
      drawerScreenY);
}

void handleDroppedFiles(AppState& app, HDROP hDrop) {
  if (!hDrop) return;
  const UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFFu, nullptr, 0);
  const UINT limit = std::min<UINT>(fileCount, static_cast<UINT>(ponpon::FileDrawerController::kMaxEntries));
  int addedCount = 0;
  int duplicateCount = 0;
  int fullCount = 0;
  int rejectedCount = 0;
  const int64_t nowMs = currentUnixMs();

  for (UINT i = 0; i < limit; ++i) {
    const UINT needed = DragQueryFileW(hDrop, i, nullptr, 0);
    if (needed == 0 || needed > 1020u) {
      ++rejectedCount;
      continue;
    }
    std::wstring pathBuf(static_cast<size_t>(needed) + 1u, L'\0');
    const UINT copied = DragQueryFileW(hDrop, i, pathBuf.data(), needed + 1u);
    if (copied == 0) {
      ++rejectedCount;
      continue;
    }
    pathBuf.resize(copied);

    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(pathBuf.c_str(), GetFileExInfoStandard, &fad)) {
      ++rejectedCount;
      continue;
    }
    uint64_t sizeBytes = 0;
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
      sizeBytes = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) |
                  static_cast<uint64_t>(fad.nFileSizeLow);
    }

    const std::string pathUtf8 = wideToUtf8(pathBuf);
    const auto status = app.drawer.addEntry(pathUtf8, {}, sizeBytes, nowMs);
    if (status == ponpon::DrawerAddStatus::Added) {
      ++addedCount;
    } else if (status == ponpon::DrawerAddStatus::Duplicate) {
      ++duplicateCount;
    } else if (status == ponpon::DrawerAddStatus::Full) {
      ++fullCount;
    } else {
      ++rejectedCount;
    }
  }
  DragFinish(hDrop);

  if (addedCount > 0 || duplicateCount > 0) {
    const bool wasHidden = !app.drawer.isDesiredVisible();
    if (wasHidden) {
      const ponpon::SceneSnapshot& s = app.pet.snapshot();
      app.drawer.setVisible(
          true,
          s.x,
          s.floorY,
          static_cast<float>(app.workWidth),
          static_cast<float>(app.workHeight),
          s.scale * std::max(1.0f, s.dpiScale),
          s.house.x,
          s.house.visible,
          false);
      saveAppSettings(app);
    }
    app.drawer.triggerDropFeedback(addedCount);
    if (addedCount > 0) {
      saveFileDrawer(app);
    }
  }

  if (!app.drawerPanel.isOpen()) {
    wchar_t msg[128] = {};
    if (addedCount == 1) {
      _snwprintf_s(msg, std::size(msg), static_cast<size_t>(-1),
                   L"Kept it in my drawer! (%zu)", app.drawer.count());
    } else if (addedCount > 1) {
      _snwprintf_s(msg, std::size(msg), static_cast<size_t>(-1),
                   L"Kept %d files in my drawer! (%zu)", addedCount, app.drawer.count());
    } else if (duplicateCount > 0) {
      _snwprintf_s(msg, std::size(msg), static_cast<size_t>(-1),
                   L"Already kept in my drawer!");
    } else if (fullCount > 0) {
      _snwprintf_s(msg, std::size(msg), static_cast<size_t>(-1),
                   L"My drawer is full! (%zu/%zu)", app.drawer.count(), ponpon::FileDrawerController::kMaxEntries);
    } else if (rejectedCount > 0) {
      _snwprintf_s(msg, std::size(msg), static_cast<size_t>(-1),
                   L"Couldn't keep that file.");
    }
    if (msg[0] != L'\0') {
      // Always show file-stash speech bubbles coming from Ponpon, not the drawer
      showSpeechBubble(app, msg, false);
    }
  }
}

void showDrawerContextMenu(AppState& app, int /*screenX*/, int /*screenY*/) {
  wchar_t openBuf[96] = {};
  _snwprintf_s(openBuf, std::size(openBuf), static_cast<size_t>(-1),
               L"Open File Drawer");
  wchar_t countBuf[32] = {};
  _snwprintf_s(countBuf, std::size(countBuf), static_cast<size_t>(-1),
               L"%zu", app.drawer.count());

  ponpon::ModernMenuSpec spec{};
  spec.minWidthPx = 228;
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kDrawerCmdOpenPanel, ponpon::UiIcon::Folder, openBuf, countBuf, false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kDrawerCmdResetPos, ponpon::UiIcon::Reset, L"Reset Drawer Position", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kDrawerCmdHideDrawer, ponpon::UiIcon::Hide, L"Hide File Drawer", L"", false, false, false, false, false, {}});

  const ponpon::ui::PanelAnchor anchor = makePanelAnchor(app);
  ensureContextMenuWindow(app);
  app.contextMenu.showAnchored(
      anchor,
      std::move(spec),
      [&app, anchor](UINT cmd) {
        if (cmd == kDrawerCmdOpenPanel) {
          openDrawerPanel(app, &anchor);
        } else if (cmd == kDrawerCmdResetPos) {
          const ponpon::SceneSnapshot& s = app.pet.snapshot();
          app.hasCustomDrawerPos = false;
          app.drawer.resetLayout(
              s.x,
              s.floorY,
              static_cast<float>(app.workWidth),
              static_cast<float>(app.workHeight),
              s.scale * std::max(1.0f, s.dpiScale),
              s.house.x,
              s.house.visible);
          saveAppSettings(app);
        } else if (cmd == kDrawerCmdHideDrawer) {
          app.drawerPanel.close();
          const ponpon::SceneSnapshot& s = app.pet.snapshot();
          app.drawer.setVisible(
              false,
              s.x,
              s.floorY,
              static_cast<float>(app.workWidth),
              static_cast<float>(app.workHeight),
              s.scale * std::max(1.0f, s.dpiScale),
              s.house.x,
              s.house.visible,
              false);
          saveAppSettings(app);
        }
        refreshClickThroughFromCursor(app);
      },
      [&app]() { refreshClickThroughFromCursor(app); });
}

void executeContextCommand(
    AppState& app,
    UINT cmd,
    const ponpon::ui::PanelAnchor* anchorOverride = nullptr) {
  const bool sleepingOrHiding = app.pet.isSleepingOrHiding();
  const bool alwaysUpright = (app.pet.posePreference() == ponpon::PosePreference::AlwaysUpright);
  const bool houseVisible = app.pet.isHouseVisible();
  const bool drawerVisible = app.drawer.isDesiredVisible();

  const bool inFocus = isInBreakFocusPhase(app);

  switch (cmd) {
    case kCmdFeedSeed:
      if (inFocus) {
        showFocusBusyMessage(app);
        break;
      }
      app.pet.commandFeedSeed(true);
      break;
    case kCmdBallToggle:
      if (inFocus) {
        showFocusBusyMessage(app);
        break;
      }
      if (app.pet.isBallSessionActive()) {
        app.pet.commandDismissBall();
      } else {
        app.pet.commandPlayBall();
      }
      break;
    case kCmdKickBall:
      if (inFocus) {
        showFocusBusyMessage(app);
        break;
      }
      app.pet.commandKickBall();
      break;
    case kCmdZoomies:
      if (inFocus) {
        showFocusBusyMessage(app);
        break;
      }
      app.pet.commandZoomies();
      break;
    case kCmdWakeOrNap:
      if (inFocus) {
        showFocusBusyMessage(app);
        break;
      }
      if (sleepingOrHiding) {
        app.pet.commandWake();
      } else {
        app.pet.commandNap();
      }
      break;
    case kCmdHideAtEdge:
      app.pet.commandHideAtEdge();
      break;
    case kCmdOpenDrawerMenu:
      openDrawerPanel(app, anchorOverride);
      break;
    case kCmdToggleDrawer: {
      if (drawerVisible) {
        app.drawerPanel.close();
      }
      const ponpon::SceneSnapshot& s = app.pet.snapshot();
      app.drawer.setVisible(
          !drawerVisible,
          s.x,
          s.floorY,
          static_cast<float>(app.workWidth),
          static_cast<float>(app.workHeight),
          s.scale * std::max(1.0f, s.dpiScale),
          s.house.x,
          s.house.visible,
          false);
      saveAppSettings(app);
      break;
    }
    case kCmdBreakTogether: {
      POINT pt{};
      if (!GetCursorPos(&pt)) {
        pt.x = app.workLeft + app.workWidth / 2;
        pt.y = app.workTop + app.workHeight / 2;
      }
      openBreakSettings(app, pt.x, pt.y, anchorOverride);
      break;
    }
    case kCmdAntiDistraction: {
      POINT pt{};
      if (!GetCursorPos(&pt)) {
        pt.x = app.workLeft + app.workWidth / 2;
        pt.y = app.workTop + app.workHeight / 2;
      }
      openAntiDistractionPanel(app, pt.x, pt.y, anchorOverride);
      break;
    }
    case kCmdReminders: {
      POINT pt{};
      if (!GetCursorPos(&pt)) {
        pt.x = app.workLeft + app.workWidth / 2;
        pt.y = app.workTop + app.workHeight / 2;
      }
      openRemindersPanel(app, pt.x, pt.y, anchorOverride);
      break;
    }
    case kCmdToggleHouse:
      app.pet.setHouseVisible(!houseVisible);
      saveAppSettings(app);
      break;
    case kCmdAlwaysUpright:
      app.pet.setPosePreference(
          alwaysUpright ? ponpon::PosePreference::Auto : ponpon::PosePreference::AlwaysUpright);
      saveAppSettings(app);
      break;
    case kCmdResetPosition: {
      app.pet.restoreToCenter();
      app.hasCustomHouseNormX = false;
      app.hasCustomDrawerPos = false;
      const ponpon::SceneSnapshot& s = app.pet.snapshot();
      app.drawer.resetLayout(
          s.x,
          s.floorY,
          static_cast<float>(app.workWidth),
          static_cast<float>(app.workHeight),
          s.scale * std::max(1.0f, s.dpiScale),
          s.house.x,
          s.house.visible);
      saveAppSettings(app);
      break;
    }
    case kCmdScale075:
      app.pet.setScale(0.75f);
      saveAppSettings(app);
      break;
    case kCmdScale100:
      app.pet.setScale(1.00f);
      saveAppSettings(app);
      break;
    case kCmdScale125:
      app.pet.setScale(1.25f);
      saveAppSettings(app);
      break;
    case kCmdScale150:
      app.pet.setScale(1.50f);
      saveAppSettings(app);
      break;
    case kCmdStartWithWindows:
      app.startWithWindows = !app.startWithWindows;
      syncWindowsStartupSetting(app.startWithWindows);
      saveAppSettings(app);
      break;
    case kCmdFactoryReset: {
      const RECT wa{app.workLeft, app.workTop, app.workLeft + app.workWidth, app.workTop + app.workHeight};
      ensureFactoryResetDialogWindow(app);
      app.factoryResetDialog.openCentered(wa, queryWindowDpiScale(app.hwnd));
      break;
    }
    case kCmdQuit:
      saveReminders(app);
      saveAntiDistraction(app);
      saveBreakTogether(app);
      saveAppSettings(app);
      PostQuitMessage(0);
      break;
    default:
      break;
  }
}

void performFactoryReset(AppState& app) {
  // 1. Close all open menus, panels, popups, bubbles, and badges
  app.contextMenu.close();
  app.factoryResetDialog.close();
  app.drawerPanel.close();
  app.breakSettings.close();
  app.breakToast.hide();
  app.antiDistractionPanel.close();
  app.remindersPanel.close();
  app.reminderBubble.hide();
  app.missedReminderBadge.hide();
  app.speechBubble.hide();
  app.arrivalBubble.hide();

  // 2. Stop bridge before deleting persisted files
  app.extensionBridge.stop();

  // 3. Delete all persisted app data files (and any temp files)
  const std::wstring toDelete[] = {
      getSettingsPath(),
      getSettingsPath() + L".tmp",
      getDrawerDataPath(),
      getDrawerDataPath() + L".tmp",
      getBreakDataPath(),
      getBreakDataPath() + L".tmp",
      getAntiDistractionDataPath(),
      getAntiDistractionDataPath() + L".tmp",
      getRemindersDataPath(),
      getRemindersDataPath() + L".tmp",
      getFirstArrivalDataPath(),
      getFirstArrivalDataPath() + L".tmp",
  };
  for (const auto& path : toDelete) {
    DeleteFileW(path.c_str());
  }

  // Truncate old log cleanly and record the fresh start
  {
    std::ofstream ofs(std::filesystem::path(getLogPath()), std::ios::binary | std::ios::trunc);
    ofs.close();
  }

  // 4. Reset all in-memory engines, timers, drag flags, and visuals to fresh defaults
  const int64_t nowMs = currentEpochMs();
  app.drawer.clearAll();
  app.breakEngine = ponpon::BreakTogetherEngine{};
  app.antiDistraction = ponpon::AntiDistractionEngine{};
  app.reminders = ponpon::RemindersEngine{};
  app.pendingImpactCloseTabId = -1;
  app.pendingImpactCloseDomain.clear();
  app.pendingImpactCloseDeadlineMs = 0;
  app.countdownWasActive = false;
  app.prevGlassImpactActive = false;
  app.prevKickPhase = ponpon::KickBallPhase::Idle;
  app.lastRemindersTickMs = 0;
  app.lastAntiDistractionSyncMs = 0;
  app.lastBreakSyncMs = 0;
  app.antiDistractionSaveAccumSec = 0.0f;
  app.breakSaveAccumSec = 0.0f;
  app.lastSyncedBreakPhase = ponpon::BreakPhase::Idle;
  app.focusMsgIndex = 0;
  app.bubblePreferDrawer = false;
  app.lastPanelDrawerX = -9999.0f;
  app.lastPanelDrawerY = -9999.0f;
  app.draggingHouse = false;
  app.houseDragMoved = false;
  app.hasCustomHouseNormX = false;
  app.customHouseNormX = 0.72f;
  app.draggingDrawer = false;
  app.drawerDragMoved = false;
  app.hasCustomDrawerPos = false;
  app.customDrawerNormX = 0.35f;
  app.customDrawerNormY = 0.96f;
  app.draggingSignpost = false;
  app.signpostDragMoved = false;
  app.arrivalBubbleHovered = false;
  app.startWithWindows = true;
  syncWindowsStartupSetting(true);

  app.pet.resetForFactoryReset();
  {
    const ponpon::SceneSnapshot& s = app.pet.snapshot();
    const float es = s.scale * std::max(1.0f, s.dpiScale);
    app.drawer.initialize(
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        es,
        s.house.x,
        s.house.visible);
    app.drawer.setVisible(
        false,
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        es,
        s.house.x,
        s.house.visible,
        true);
  }
  const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.getSnapshot(nowMs);
  syncBreakTogetherVisuals(app, bSnap, true);
  app.extensionBridge.setEnabled(false);
  app.extensionBridge.start(app.antiDistraction.bridgeToken(), app.antiDistraction.pairedExtensionId());

  // 5. Persist and begin a brand-new First Arrival sequence
  app.firstArrivalRecord = ponpon::makeFreshFirstArrivalRecord(nowMs, "factory-reset");
  saveFirstArrival(app);
  app.firstArrival.hydrate(app.firstArrivalRecord);
  writeLogLine(L"[FactoryReset] Cleared all app data and started fresh First Arrival sequence");
  refreshClickThroughFromCursor(app);
}

ponpon::ModernMenuSpec buildMainContextMenuSpec(AppState& app) {
  const bool isNapping = (app.pet.state() == ponpon::HamsterState::Sleep);
  const bool ballActive = app.pet.isBallSessionActive();
  const bool houseVisible = app.pet.isHouseVisible();
  const bool drawerVisible = app.drawer.isDesiredVisible();

  wchar_t statusBuf[128] = {};
  _snwprintf_s(
      statusBuf,
      std::size(statusBuf),
      static_cast<size_t>(-1),
      L"Ponpon \u00B7 %ls \u00B7 %.0f FPS",
      ponpon::stateLabelW(app.pet.state()),
      app.measuredFps);

  ponpon::ModernMenuSpec spec{};
  spec.minWidthPx = 286;
  // Windows 11 style quick-action icon bar
  spec.quickActions = {
      {kCmdFeedSeed, ponpon::UiIcon::Seed, L"Feed", false, false},
      {kCmdBallToggle, ponpon::UiIcon::Ball, L"Ball", ballActive, false},
      {kCmdZoomies, ponpon::UiIcon::Zoomies, L"Zoom", false, false},
      {kCmdWakeOrNap, ponpon::UiIcon::Nap, L"Nap", isNapping, false},
  };

  const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.getSnapshot(currentEpochMs());
  std::wstring breakHint;
  if (bSnap.active && bSnap.phase != ponpon::BreakPhase::Idle) {
    breakHint = (bSnap.phase == ponpon::BreakPhase::FocusComplete)
        ? L"Break"
        : (bSnap.phase == ponpon::BreakPhase::BreakComplete)
              ? L"Focus"
              : utf8ToWide(bSnap.formattedTime);
  }

  const ponpon::AntiDistractionSnapshot adSnap = enrichAntiDistractionSnapshot(app, currentEpochMs());
  std::wstring adHint;
  if (!adSnap.settings.enabled) {
    adHint = L"Off";
  } else if (!adSnap.extensionPaired) {
    adHint = L"Pair";
  } else if (!adSnap.extensionConnected) {
    adHint = L"Wait";
  } else if (adSnap.exceededCount > 0) {
    wchar_t hb[32] = {};
    _snwprintf_s(hb, std::size(hb), static_cast<size_t>(-1), L"%d/%d", adSnap.exceededCount, adSnap.monitoredCount);
    adHint = hb;
  } else if (adSnap.monitoredCount > 0) {
    wchar_t hb[32] = {};
    _snwprintf_s(hb, std::size(hb), static_cast<size_t>(-1), L"%d sites", adSnap.monitoredCount);
    adHint = hb;
  }

  const ponpon::ReminderSnapshot remSnap = app.reminders.snapshot();
  std::wstring remHint;
  if (remSnap.missedCount > 0) {
    wchar_t rb[32] = {};
    _snwprintf_s(rb, std::size(rb), static_cast<size_t>(-1), L"%d missed", remSnap.missedCount);
    remHint = rb;
  } else if (remSnap.upcomingCount > 0) {
    wchar_t rb[32] = {};
    _snwprintf_s(rb, std::size(rb), static_cast<size_t>(-1), L"%d", remSnap.upcomingCount);
    remHint = rb;
  }

  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdBreakTogether, ponpon::UiIcon::Clock, L"Break Together", breakHint, false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdAntiDistraction, ponpon::UiIcon::Shield, L"Anti-Distraction", adHint, false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdReminders, ponpon::UiIcon::Bell, L"Reminders", remHint, false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdToggleDrawer, ponpon::UiIcon::Folder, drawerVisible ? L"Hide File Drawer" : L"Show File Drawer", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdToggleHouse, ponpon::UiIcon::House, houseVisible ? L"Hide House" : L"Show House", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdMoreOptions, ponpon::UiIcon::More, L"More Options", L"", false, false, false, true, true, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::InfoFooter, 0, ponpon::UiIcon::None, statusBuf, L"", false, false, false, false, false, {}});
  return spec;
}

ponpon::ModernMenuSpec buildMoreOptionsMenuSpec(const AppState& app) {
  const float currentScale = app.pet.scale();
  ponpon::ModernMenuSpec spec{};
  spec.minWidthPx = 286;
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdMenuBack, ponpon::UiIcon::Back, L"Back", L"", false, false, false, true, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});

  ponpon::ModernMenuItem scaleItem{};
  scaleItem.kind = ponpon::ModernMenuItemKind::ScaleRow;
  scaleItem.label = L"Scale";
  scaleItem.scaleOptions = {
      {kCmdScale075, L"75%", std::abs(currentScale - 0.75f) < 0.05f},
      {kCmdScale100, L"100%", std::abs(currentScale - 1.00f) < 0.05f},
      {kCmdScale125, L"125%", std::abs(currentScale - 1.25f) < 0.05f},
      {kCmdScale150, L"150%", std::abs(currentScale - 1.50f) < 0.05f},
  };
  spec.items.push_back(std::move(scaleItem));
  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});

  ponpon::ModernMenuItem startupItem{};
  startupItem.kind = ponpon::ModernMenuItemKind::Action;
  startupItem.cmdId = kCmdStartWithWindows;
  startupItem.icon = ponpon::UiIcon::Power;
  startupItem.label = L"Start With Windows";
  startupItem.checked = app.startWithWindows;
  startupItem.keepOpen = true;
  startupItem.isToggle = true;
  spec.items.push_back(std::move(startupItem));

  spec.items.push_back({ponpon::ModernMenuItemKind::Separator, 0, ponpon::UiIcon::None, L"", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdFactoryReset, ponpon::UiIcon::Reset, L"Factory Reset", L"", false, false, false, false, false, {}});
  spec.items.push_back({ponpon::ModernMenuItemKind::Action, kCmdQuit, ponpon::UiIcon::Quit, L"Quit Ponpon", L"", false, false, true, false, false, {}});
  return spec;
}

void showContextMenu(AppState& app, int /*screenX*/, int /*screenY*/) {
  const ponpon::ui::PanelAnchor anchor = makePanelAnchor(app);
  ensureContextMenuWindow(app);
  app.contextMenu.showAnchored(
      anchor,
      buildMainContextMenuSpec(app),
      [&app, anchor](UINT cmd) {
        if (cmd == kCmdMoreOptions) {
          app.contextMenu.replaceSpec(buildMoreOptionsMenuSpec(app));
          return;
        }
        if (cmd == kCmdMenuBack) {
          app.contextMenu.replaceSpec(buildMainContextMenuSpec(app));
          return;
        }
        if (cmd == kCmdStartWithWindows) {
          app.startWithWindows = !app.startWithWindows;
          syncWindowsStartupSetting(app.startWithWindows);
          saveAppSettings(app);
          app.contextMenu.replaceSpec(buildMoreOptionsMenuSpec(app));
          return;
        }
        executeContextCommand(app, cmd, &anchor);
        refreshClickThroughFromCursor(app);
      },
      [&app]() { refreshClickThroughFromCursor(app); });
}

void stepAndRender(AppState& app, bool vsync = true) {
  const auto now = std::chrono::steady_clock::now();
  const float rawDt = std::chrono::duration<float>(now - app.lastTick).count();
  app.lastTick = now;
  const float dt = ponpon::clampf(rawDt, 0.001f, 0.05f);

  // Poll global Windows cursor so Ponpon tracks cursor smoothly even when click-through
  POINT pt{};
  if (GetCursorPos(&pt)) {
    const float cursorX = static_cast<float>(pt.x - app.workLeft);
    const float cursorY = static_cast<float>(pt.y - app.workTop);
    const ponpon::SceneSnapshot& preSnap = app.pet.snapshot();
    const bool overPet = hitTestPet(preSnap, cursorX, cursorY);
    const bool overDrawer = hitTestDrawer(app, preSnap, cursorX, cursorY);
    const bool overSeed = app.pet.hitTestSeed(cursorX, cursorY);
    const bool overBall = app.pet.hitTestBall(cursorX, cursorY);
    const bool blockedForSignpost =
        app.pet.isDraggingAny() || app.draggingHouse || app.draggingDrawer ||
        overPet || overDrawer || overSeed || overBall;
    const bool overSignpostGear = !blockedForSignpost && app.breakSignpost.hitTestClientGear(cursorX, cursorY);
    const bool overSignpostBody = !blockedForSignpost && app.breakSignpost.hitTestClientBody(cursorX, cursorY);
    const bool overSignpost = !blockedForSignpost && hitTestSignpost(app, cursorX, cursorY);
    app.breakSignpost.setHoverState(overSignpostBody || (app.draggingSignpost && !app.signpostDragMoved), overSignpostGear && !app.draggingSignpost);
    app.drawer.setHovered(overDrawer && !app.pet.isDraggingAny() && !app.draggingHouse && !app.draggingSignpost);
    const bool overEntity = app.pet.isDraggingAny() || app.draggingHouse || app.draggingDrawer ||
                            app.draggingSignpost || overPet || overDrawer || overSignpost ||
                            overSeed || overBall ||
                            hitTestHouse(preSnap, cursorX, cursorY);
    updateClickThrough(app, !overEntity);

    const bool cursorMoved = (pt.x != app.lastCursorScreenX || pt.y != app.lastCursorScreenY);
    if (cursorMoved) {
      app.lastCursorScreenX = pt.x;
      app.lastCursorScreenY = pt.y;
      const float dx = cursorX - preSnap.x;
      const float dy = cursorY - preSnap.y;
      const float nearRadius = 260.0f * std::max(1.0f, preSnap.scale * std::max(1.0f, preSnap.dpiScale));
      if (overEntity || (dx * dx + dy * dy <= nearRadius * nearRadius)) {
        app.lastActiveInteraction = now;
      }
    } else if (overEntity || app.pet.isDraggingAny() || app.draggingHouse || app.draggingDrawer || app.draggingSignpost) {
      app.lastActiveInteraction = now;
    }

    if (!app.pet.isDraggingAny() && !app.draggingHouse && !app.draggingDrawer && !app.draggingSignpost) {
      app.pet.onPointerMove(cursorX, cursorY, overPet);
    }
  }

  ponpon::SceneSnapshot renderSnap = app.pet.update(dt);
  const float effScale = renderSnap.scale * std::max(1.0f, renderSnap.dpiScale);
  const uint32_t dropSessionId = app.pet.committedManualDropSessionId();
  if (dropSessionId != 0) {
    const ponpon::Vec2 dropPos = app.pet.committedManualDropPos();
    if (app.drawer.onManualPetDropCommitted(
            dropSessionId,
            dropPos.x,
            renderSnap.floorY,
            static_cast<float>(app.workWidth),
            static_cast<float>(app.workHeight),
            effScale,
            renderSnap.house.x,
            renderSnap.house.visible)) {
      app.hasCustomDrawerPos = false;
    }
    app.signpostAnchor.onManualPetDropCommitted(
        dropSessionId,
        dropPos.x,
        renderSnap.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        effScale,
        renderSnap.house.x,
        renderSnap.house.visible,
        app.drawer.targetX(),
        app.drawer.visible() && app.drawer.isDesiredVisible());
  }
  app.drawer.step(
      dt,
      renderSnap.x,
      renderSnap.floorY,
      static_cast<float>(app.workWidth),
      static_cast<float>(app.workHeight),
      effScale,
      renderSnap.house.x,
      renderSnap.house.visible);
  {
    const ponpon::DrawerVisualState& ds = app.drawer.state();
    renderSnap.drawer.visible = ds.visible;
    renderSnap.drawer.x = ds.x;
    renderSnap.drawer.y = ds.y;
    renderSnap.drawer.opacity = ds.opacity;
    renderSnap.drawer.open = ds.open;
    renderSnap.drawer.hover = ds.hover;
    renderSnap.drawer.bounce = ds.bounce;
    renderSnap.drawer.tilt = ds.tilt;
    renderSnap.drawer.facing = ds.facing;
    renderSnap.drawer.fileCount = ds.fileCount;
    renderSnap.drawer.paperPop = ds.paperPop;

    const float dpi = queryWindowDpiScale(app.hwnd);
    const RECT wa{app.workLeft, app.workTop, app.workLeft + app.workWidth, app.workTop + app.workHeight};
    if (app.speechBubble.isVisible()) {
      float ax = 0.0f;
      float ay = 0.0f;
      computeBubbleAnchor(app, app.bubblePreferDrawer, ax, ay);
      app.speechBubble.tick(ax, ay, wa, dpi);
    }
    if (app.drawerPanel.isOpen() && !app.drawerPanel.isDraggingOut() &&
        ds.repositionPhase == ponpon::DrawerRepositionPhase::Idle &&
        (std::abs(ds.x - app.lastPanelDrawerX) > 2.0f || std::abs(ds.y - app.lastPanelDrawerY) > 2.0f)) {
      app.lastPanelDrawerX = ds.x;
      app.lastPanelDrawerY = ds.y;
      const float drawerScreenX = static_cast<float>(app.workLeft) + ds.x;
      const float drawerScreenY =
          static_cast<float>(app.workTop) + ds.y - std::max(0.0f, 52.0f * (effScale - dpi));
      app.drawerPanel.refresh(
          makePanelAnchor(app),
          drawerScreenX,
          drawerScreenY);
    }

    // Break Together wall-clock sync (every ~120ms), stationary signpost, silent toast, Study Buddy props
    const int64_t epochMs = currentEpochMs();
    if (epochMs - app.lastBreakSyncMs >= 120 || app.lastBreakSyncMs == 0) {
      app.lastBreakSyncMs = epochMs;
      const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.syncNow(epochMs, ponpon::BreakSyncReason::Normal);
      if (bSnap.phase != app.lastSyncedBreakPhase) {
        app.lastSyncedBreakPhase = bSnap.phase;
        saveBreakTogether(app);
      }
      if (bSnap.reminderDue) {
        app.pet.triggerBreakReminderNudge();
        showSpeechBubble(
            app,
            bSnap.phase == ponpon::BreakPhase::FocusComplete
                ? L"Ready for our break?"
                : L"Ready to focus again?",
            false,
            3400);
      }
      syncBreakTogetherVisuals(app, bSnap, false);
      app.breakSaveAccumSec += dt;
      if (bSnap.active && app.breakSaveAccumSec >= 5.0f) {
        app.breakSaveAccumSec = 0.0f;
        saveBreakTogether(app);
      }
    }
    app.signpostAnchor.step(dt);
    app.breakSignpost.renderToBuffer(
        app.breakEngine.getSnapshot(epochMs),
        app.signpostAnchor.state(),
        dpi);
    {
      ponpon::Dx11Renderer::OverlaySprite sp{};
      sp.visible = app.breakSignpost.bufferVisible();
      sp.screenX = app.breakSignpost.clientX();
      sp.screenY = app.breakSignpost.clientY();
      sp.width = app.breakSignpost.bufferWidth();
      sp.height = app.breakSignpost.bufferHeight();
      sp.opacity = app.breakSignpost.bufferOpacity();
      sp.version = app.breakSignpost.bufferVersion();
      sp.bgraPixels = app.breakSignpost.bgraPixels();
      app.renderer.setSignpostSprite(sp);
    }
    // Anti-Distraction companion browser extension bridge tick & ball-impact synchronized close
    {
      const auto outcomes = app.extensionBridge.popCloseOutcomes();
      for (const auto& oc : outcomes) {
        const auto ev = app.antiDistraction.onTabCloseResult(oc.closed, oc.domain, epochMs);
        applyAntiDistractionEvents(app, ev, epochMs);
      }

      // Detect the exact frame the kicked ball slams into the screen glass.
      const auto kickPhaseNow = app.pet.kickBallPhase();
      const bool glassImpactNow = renderSnap.ballGlassImpact.active;
      const bool impactJustHit =
          (kickPhaseNow == ponpon::KickBallPhase::ScreenImpact &&
           app.prevKickPhase != ponpon::KickBallPhase::ScreenImpact) ||
          (glassImpactNow && !app.prevGlassImpactActive);
      app.prevKickPhase = kickPhaseNow;
      app.prevGlassImpactActive = glassImpactNow;

      if (app.pendingImpactCloseTabId >= 0) {
        const ponpon::BrowserPresence curP = app.extensionBridge.latestPresence(epochMs);
        const bool leftTarget =
            !curP.extensionConnected || !curP.browserFocused || curP.tabId != app.pendingImpactCloseTabId;
        if (leftTarget) {
          app.pendingImpactCloseTabId = -1;
          app.pendingImpactCloseDomain.clear();
          app.pendingImpactCloseDeadlineMs = 0;
          if (app.countdownWasActive && app.speechBubble.isCountdownMode()) {
            app.countdownWasActive = false;
            app.speechBubble.hide();
          }
          showSpeechBubble(app, L"Nice refocus! Countdown canceled.", false, 2800);
        } else if (
            impactJustHit ||
            epochMs >= app.pendingImpactCloseDeadlineMs ||
            kickPhaseNow == ponpon::KickBallPhase::Idle) {
          app.extensionBridge.queueCloseTab(app.pendingImpactCloseTabId, app.pendingImpactCloseDomain);
          app.pendingImpactCloseTabId = -1;
          app.pendingImpactCloseDomain.clear();
          app.pendingImpactCloseDeadlineMs = 0;
          if (app.countdownWasActive && app.speechBubble.isCountdownMode()) {
            app.countdownWasActive = false;
            app.speechBubble.hide();
          }
        }
      } else if (impactJustHit) {
        const auto curSnap = app.antiDistraction.getSnapshot(epochMs);
        if (curSnap.countdown.active &&
            curSnap.countdown.kickTriggered &&
            !curSnap.countdown.isTest &&
            curSnap.countdown.tabId >= 0 &&
            (curSnap.countdown.endTimeMs - epochMs) <= 2200) {
          // Ball arrived slightly ahead of timer — close right on the impact frame.
          const int64_t tid = curSnap.countdown.tabId;
          const std::string dom = curSnap.countdown.domain;
          app.antiDistraction.finishCountdownOnImpact();
          app.extensionBridge.queueCloseTab(tid, dom);
          if (app.countdownWasActive && app.speechBubble.isCountdownMode()) {
            app.countdownWasActive = false;
            app.speechBubble.hide();
          }
        }
      }

      if (epochMs - app.lastAntiDistractionSyncMs >= 200 || app.lastAntiDistractionSyncMs == 0) {
        app.lastAntiDistractionSyncMs = epochMs;
        const ponpon::BrowserPresence presence = app.extensionBridge.latestPresence(epochMs);
        const auto adEv = app.antiDistraction.tick(presence, epochMs);
        applyAntiDistractionEvents(app, adEv, epochMs);
        const auto adSnap = enrichAntiDistractionSnapshot(app, epochMs);
        app.extensionBridge.setFastPoll(
            (adSnap.countdown.active && !adSnap.countdown.isTest) || app.pendingImpactCloseTabId >= 0);
        if (adSnap.countdown.active) {
          syncCountdownSpeechBubble(app, adSnap);
        }
        if (app.antiDistractionPanel.isOpen()) {
          app.antiDistractionPanel.updateSnapshot(adSnap);
        }
        app.antiDistractionSaveAccumSec += dt;
        if (adSnap.settings.enabled && adSnap.matchedRuleDomain.size() > 0 && app.antiDistractionSaveAccumSec >= 10.0f) {
          app.antiDistractionSaveAccumSec = 0.0f;
          saveAntiDistraction(app);
        }
      } else {
        const auto adSnap = app.antiDistraction.getSnapshot(epochMs);
        app.extensionBridge.setFastPoll(
            (adSnap.countdown.active && !adSnap.countdown.isTest) || app.pendingImpactCloseTabId >= 0);
        if (adSnap.countdown.active) {
          syncCountdownSpeechBubble(app, adSnap);
        }
      }
    }

    // Reminders wall-clock tick, Ponpon wake/perk reaction, queued speech bubble & missed badge
    {
      if (epochMs - app.lastRemindersTickMs >= 500 || app.lastRemindersTickMs == 0) {
        app.lastRemindersTickMs = epochMs;
        const size_t prevBubbleCount = app.reminders.activeBubbles().size();
        bool dirty = false;
        // Live reminders while Ponpon is running always wake Ponpon & display a bubble.
        // Overdue reminders from while the app was closed are still marked missed on startup load.
        const auto notifs = app.reminders.tick(epochMs, true, dirty);
        const size_t nextBubbleCount = app.reminders.activeBubbles().size();
        if (nextBubbleCount > prevBubbleCount) {
          const auto& newest = app.reminders.activeBubbles().back();
          if (app.pet.isSleepingOrHiding()) {
            app.pet.commandWake();
          } else if (
              !app.pet.isDraggingAny() &&
              !app.pet.isBallSessionActive() &&
              !isInBreakFocusPhase(app) &&
              app.pet.feedingPhase() == ponpon::FeedingPhase::None &&
              (app.pet.state() == ponpon::HamsterState::Idle ||
               app.pet.state() == ponpon::HamsterState::Walk ||
               app.pet.state() == ponpon::HamsterState::Sniff ||
               app.pet.state() == ponpon::HamsterState::LookAround)) {
            app.pet.commandWake();
          }
          app.pet.triggerBreakReminderNudge();
          writeLogLine(
              L"[Reminders] Fired '" + utf8ToWide(newest.title) +
              L"' (bubbles=" + std::to_wstring(nextBubbleCount) + L")");
        }
        if (dirty) {
          saveReminders(app);
          if (app.remindersPanel.isOpen()) {
            app.remindersPanel.updateSnapshot(app.reminders.snapshot());
          }
        }
        for (const auto& ev : notifs) {
          sendSilentDesktopNotification(app, ev.title, ev.body);
        }
      }
      float rAx = 0.0f;
      float rAyTop = 0.0f;
      computeBubbleAnchor(app, false, rAx, rAyTop);
      const float rAyBottom = static_cast<float>(app.workTop) + renderSnap.floorY;
      const auto remSnapNow = app.reminders.snapshot();
      const bool showRemBubble = !app.speechBubble.isCountdownMode();
      if (app.reminderBubbleCreated || (showRemBubble && !remSnapNow.activeBubbles.empty())) {
        ensureReminderBubbleWindow(app);
        app.reminderBubble.syncAndTick(remSnapNow.activeBubbles, rAx, rAyTop, rAyBottom, wa, dpi, showRemBubble);
      }
      if (app.missedReminderBadgeCreated || !remSnapNow.missedUnacked.empty()) {
        ensureMissedReminderBadgeWindow(app);
        app.missedReminderBadge.syncAndPosition(
            remSnapNow.missedUnacked,
            rAx,
            rAyTop,
            wa,
            dpi,
            app.reminderBubble.isVisible(),
            app.reminderBubble.windowRect());
      }

      // One-time First Arrival sequence + always-on eating speech bubble
      // Priority: Anti-Distraction countdown > Reminder bubble > Eating ("nam nam nam") > First Arrival
      const bool higherPriorityBubble =
          app.speechBubble.isCountdownMode() || app.reminderBubble.isVisible();
      const bool eatingSeedNow = (app.pet.feedingPhase() == ponpon::FeedingPhase::Eating);
      if (!eatingSeedNow) {
        app.eatingBubbleDismissed = false;
      }
      const bool showEatingBubble = eatingSeedNow && !app.eatingBubbleDismissed;
      const bool petVisibleNow = (app.pet.state() != ponpon::HamsterState::Hide);
      ponpon::FirstArrivalStepInput faIn{};
      faIn.dt = dt;
      faIn.petVisible = petVisibleNow;
      faIn.petState = app.pet.state();
      faIn.hugPhase = app.pet.hugPhase();
      faIn.feedingPhase = app.pet.feedingPhase();
      faIn.hasActiveSeed = app.pet.hasActiveSeed();
      faIn.meaningfulCursorContact = app.pet.hasMeaningfulFirstArrivalContact();
      faIn.bubbleHovered = app.arrivalBubbleHovered;
      faIn.higherPriorityBubbleActive = higherPriorityBubble || showEatingBubble;
      const ponpon::FirstArrivalStepOutput faOut = app.firstArrival.step(faIn);
      app.pet.setFirstArrivalState(faOut.active, faOut.behaviorMode);
      if (faOut.triggerCuriousNotice) {
        app.pet.triggerFirstArrivalNotice();
      }
      if (!faOut.progressPatches.empty()) {
        applyFirstArrivalPatches(app, faOut.progressPatches, epochMs);
      }

      ponpon::FirstArrivalBubble activeBubble = faOut.bubble;
      bool hasActiveBubble = faOut.hasBubble;
      if (showEatingBubble) {
        activeBubble.id = "eating:nam";
        activeBubble.stage = ponpon::FirstArrivalStage::Done;
        activeBubble.text = L"nam nam nam";
        hasActiveBubble = true;
      }
      const bool allowArrival = !higherPriorityBubble && !app.factoryResetDialog.isOpen();
      if (app.arrivalBubbleCreated || (hasActiveBubble && allowArrival)) {
        ensureArrivalBubbleWindow(app);
        app.arrivalBubble.syncAndTick(
            hasActiveBubble,
            activeBubble,
            rAx,
            rAyTop,
            rAyBottom,
            wa,
            dpi,
            allowArrival);
      }
    }

    if (app.breakToastCreated) {
      app.breakToast.tick(wa, dpi);
    }
    const float studyPropAmt = app.pet.studyPropAmount();
    if (app.studyPropsCreated || studyPropAmt > 0.01f) {
      ensureStudyPropsWindow(app);
      app.studyProps.sync(
          studyPropAmt,
          app.pet.studyPageFlip(),
          app.pet.studyClockGlance(),
          static_cast<float>(app.workLeft) + renderSnap.x,
          static_cast<float>(app.workTop) + renderSnap.y,
          effScale,
          dpi,
          app.pet.totalTime());
    }
  }

  if (!app.renderer.renderFrame(renderSnap, app.pet.totalTime(), vsync)) {
    const float sinceLastRetry = std::chrono::duration<float>(now - app.lastRecoveryAttempt).count();
    if (sinceLastRetry > 0.85f) {
      app.lastRecoveryAttempt = now;
      const std::wstring err = app.renderer.diagnostics().lastError;
      writeLogLine(L"[Render] Recovering DX11 device after error: " + (err.empty() ? L"unknown" : err));
      if (!app.renderer.initialize(app.hwnd, app.workWidth, app.workHeight)) {
        writeLogLine(L"[Render] Recovery failed: " + app.renderer.diagnostics().lastError);
      } else {
        app.renderer.commitComposition();
      }
    }
  } else {
    const auto& d = app.renderer.diagnostics();
    if (d.activeQuality != app.lastLoggedQuality) {
      app.lastLoggedQuality = d.activeQuality;
      wchar_t qBuf[160] = {};
      _snwprintf_s(
          qBuf,
          std::size(qBuf),
          static_cast<size_t>(-1),
          L"[Render] Quality tier=%d gpu=%.2fms targetFps=%d",
          d.activeQuality,
          d.gpuFrameMs,
          d.targetFps);
      writeLogLine(qBuf);
    }
  }

  app.fpsFrames += 1;
  app.fpsAccumSec += std::max(0.0f, dt);
  if (app.fpsAccumSec >= 0.5f) {
    app.measuredFps = static_cast<float>(app.fpsFrames) / app.fpsAccumSec;
    app.fpsFrames = 0;
    app.fpsAccumSec = 0.0f;
  }
}

LRESULT CALLBACK overlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  AppState* app = g_app;
  if (!app) return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (app->taskbarCreatedMsg != 0 && msg == app->taskbarCreatedMsg) {
    app->trayAdded = false;
    addTrayIcon(*app);
    return 0;
  }

  switch (msg) {
    case WM_ERASEBKGND:
      return 1;

    case WM_PAINT: {
      PAINTSTRUCT ps{};
      BeginPaint(hwnd, &ps);
      EndPaint(hwnd, &ps);
      return 0;
    }

    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_NCHITTEST: {
      POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
      ScreenToClient(hwnd, &pt);
      const float cx = static_cast<float>(pt.x);
      const float cy = static_cast<float>(pt.y);
      if (hitTestAnyInteractive(*app, cx, cy)) {
        return HTCLIENT;
      }
      if (!app->clickThrough && !app->syncClickThroughPosted) {
        app->syncClickThroughPosted = true;
        PostMessageW(hwnd, kAppSyncClickThroughMsg, 0, 0);
      }
      return HTTRANSPARENT;
    }

    case kAppSyncClickThroughMsg: {
      app->syncClickThroughPosted = false;
      refreshClickThroughFromCursor(*app);
      return 0;
    }

    case kAppTrayIconMsg: {
      const UINT trayEvent = LOWORD(lParam);
      if (trayEvent == WM_LBUTTONUP || trayEvent == WM_RBUTTONUP || trayEvent == WM_CONTEXTMENU) {
        POINT pt{};
        if (GetCursorPos(&pt)) {
          showContextMenu(*app, pt.x, pt.y);
          refreshClickThroughFromCursor(*app);
        }
      }
      return 0;
    }

    case WM_DROPFILES: {
      HDROP hDrop = reinterpret_cast<HDROP>(wParam);
      handleDroppedFiles(*app, hDrop);
      return 0;
    }

    case WM_LBUTTONDOWN: {
      const float cx = static_cast<float>(GET_X_LPARAM(lParam));
      const float cy = static_cast<float>(GET_Y_LPARAM(lParam));
      const ponpon::SceneSnapshot& snap = app->pet.snapshot();
      const bool overPet = hitTestPet(snap, cx, cy);
      if (app->pet.hitTestSeed(cx, cy) || overPet || app->pet.hitTestBall(cx, cy)) {
        app->pet.onPointerDown(cx, cy, overPet);
        if (app->pet.isDraggingAny()) {
          SetCapture(hwnd);
        }
      } else if (hitTestDrawer(*app, snap, cx, cy)) {
        app->draggingDrawer = true;
        app->drawerDragMoved = false;
        app->drawerDownX = cx;
        app->drawerDownY = cy;
        app->drawerDragOffsetX = cx - app->drawer.x();
        app->drawerDragOffsetY = cy - app->drawer.y();
        SetCapture(hwnd);
      } else if (hitTestSignpost(*app, cx, cy)) {
        app->draggingSignpost = true;
        app->signpostDragMoved = false;
        app->signpostDownX = cx;
        app->signpostDownY = cy;
        app->signpostDragOffsetX = cx - app->signpostAnchor.x();
        SetCapture(hwnd);
      } else if (hitTestHouse(snap, cx, cy)) {
        app->draggingHouse = true;
        app->houseDragMoved = false;
        app->houseDownX = cx;
        app->houseDownY = cy;
        app->houseDragOffsetX = cx - snap.house.x;
        SetCapture(hwnd);
      } else {
        refreshClickThroughFromCursor(*app);
      }
      return 0;
    }

    case WM_MOUSEMOVE: {
      const float cx = static_cast<float>(GET_X_LPARAM(lParam));
      const float cy = static_cast<float>(GET_Y_LPARAM(lParam));
      if (app->pet.isDraggingAny()) {
        app->pet.onPointerMove(cx, cy, hitTestPet(app->pet.snapshot(), cx, cy));
      } else if (app->draggingDrawer) {
        if (!app->drawerDragMoved) {
          const float dpi = std::max(1.0f, app->pet.dpiScale());
          if (std::hypot(cx - app->drawerDownX, cy - app->drawerDownY) > 6.0f * dpi) {
            app->drawerDragMoved = true;
          }
        }
        if (app->drawerDragMoved) {
          const ponpon::SceneSnapshot& s = app->pet.snapshot();
          // Drawer moves strictly horizontally along the ground (floorY)
          app->drawer.setManualPosition(
              cx - app->drawerDragOffsetX,
              s.floorY,
              static_cast<float>(app->workWidth),
              static_cast<float>(app->workHeight),
              s.floorY,
              s.scale * std::max(1.0f, s.dpiScale));
        }
      } else if (app->draggingSignpost) {
        if (!app->signpostDragMoved) {
          const float dpi = std::max(1.0f, app->pet.dpiScale());
          if (std::hypot(cx - app->signpostDownX, cy - app->signpostDownY) > 5.0f * dpi) {
            app->signpostDragMoved = true;
          }
        }
        if (app->signpostDragMoved) {
          SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
          const ponpon::SceneSnapshot& s = app->pet.snapshot();
          app->signpostAnchor.setManualX(
              cx - app->signpostDragOffsetX,
              s.floorY,
              static_cast<float>(app->workWidth),
              static_cast<float>(app->workHeight),
              s.scale * std::max(1.0f, s.dpiScale));
        }
      } else if (app->draggingHouse) {
        if (!app->houseDragMoved) {
          const float dpi = std::max(1.0f, app->pet.dpiScale());
          if (std::hypot(cx - app->houseDownX, cy - app->houseDownY) > 6.0f * dpi) {
            app->houseDragMoved = true;
          }
        }
        if (app->houseDragMoved) {
          app->pet.setHouseX(cx - app->houseDragOffsetX);
        }
      }
      return 0;
    }

    case WM_LBUTTONUP: {
      const float cx = static_cast<float>(GET_X_LPARAM(lParam));
      const float cy = static_cast<float>(GET_Y_LPARAM(lParam));
      const bool wasDraggingPropOrPet = app->pet.isDraggingAny();
      const bool wasDraggingHouse = app->draggingHouse;
      const bool didMoveHouse = app->houseDragMoved;
      const bool wasDraggingDrawer = app->draggingDrawer;
      const bool didMoveDrawer = app->drawerDragMoved;
      const bool wasDraggingSignpost = app->draggingSignpost;
      const bool didMoveSignpost = app->signpostDragMoved;
      if (wasDraggingPropOrPet) {
        app->pet.onPointerUp();
      }
      app->draggingHouse = false;
      app->houseDragMoved = false;
      app->draggingDrawer = false;
      app->drawerDragMoved = false;
      app->draggingSignpost = false;
      app->signpostDragMoved = false;
      if (wasDraggingDrawer) {
        if (didMoveDrawer && app->workWidth > 0 && app->workHeight > 0) {
          app->hasCustomDrawerPos = true;
          app->customDrawerNormX =
              ponpon::clampf(app->drawer.x() / static_cast<float>(app->workWidth), 0.03f, 0.97f);
          app->customDrawerNormY =
              ponpon::clampf(app->drawer.y() / static_cast<float>(app->workHeight), 0.10f, 1.0f);
          saveAppSettings(*app);
        } else {
          if (GetCapture() == hwnd) {
            ReleaseCapture();
          }
          openDrawerPanel(*app);
          refreshClickThroughFromCursor(*app);
          return 0;
        }
      } else if (wasDraggingSignpost) {
        if (GetCapture() == hwnd) {
          ReleaseCapture();
        }
        if (!didMoveSignpost) {
          if (app->breakSignpost.hitTestClientGear(cx, cy)) {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd, &pt);
            openBreakSettings(*app, pt.x, pt.y);
          } else if (app->breakSignpost.hitTestClientBody(cx, cy)) {
            triggerSignpostPrimaryClick(*app);
          }
          refreshClickThroughFromCursor(*app);
        }
        return 0;
      } else if (wasDraggingHouse) {
        if (didMoveHouse && app->workWidth > 0) {
          app->hasCustomHouseNormX = true;
          app->customHouseNormX =
              ponpon::clampf(app->pet.houseX() / static_cast<float>(app->workWidth), 0.04f, 0.96f);
          saveAppSettings(*app);
        } else {
          if (isInBreakFocusPhase(*app)) {
            showFocusBusyMessage(*app);
          } else {
            app->pet.commandFeedSeed(true);
          }
        }
      }
      if ((wasDraggingPropOrPet || wasDraggingHouse || wasDraggingDrawer) && GetCapture() == hwnd) {
        ReleaseCapture();
      }
      return 0;
    }

    case WM_CAPTURECHANGED:
    case WM_CANCELMODE: {
      app->pet.onPointerCancel();
      app->draggingHouse = false;
      app->houseDragMoved = false;
      app->draggingDrawer = false;
      app->drawerDragMoved = false;
      app->draggingSignpost = false;
      app->signpostDragMoved = false;
      return 0;
    }

    case WM_RBUTTONUP: {
      const float cx = static_cast<float>(GET_X_LPARAM(lParam));
      const float cy = static_cast<float>(GET_Y_LPARAM(lParam));
      if (hitTestDrawer(*app, app->pet.snapshot(), cx, cy)) {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(hwnd, &pt);
        showDrawerContextMenu(*app, pt.x, pt.y);
        refreshClickThroughFromCursor(*app);
      } else if (hitTestSignpost(*app, cx, cy)) {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(hwnd, &pt);
        openBreakSettings(*app, pt.x, pt.y);
        refreshClickThroughFromCursor(*app);
      } else if (hitTestAnyInteractive(*app, cx, cy)) {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(hwnd, &pt);
        showContextMenu(*app, pt.x, pt.y);
        refreshClickThroughFromCursor(*app);
      } else {
        refreshClickThroughFromCursor(*app);
      }
      return 0;
    }

    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
      syncOverlayBounds(*app);
      return 0;

    case WM_SETTINGCHANGE:
      if (wParam == SPI_SETWORKAREA) {
        syncOverlayBounds(*app);
      }
      return 0;

    case kDwmCompositionChangedMsg:
      app->renderer.commitComposition();
      return 0;

    case WM_POWERBROADCAST:
      if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
        const ponpon::BreakEngineSnapshot bSnap =
            app->breakEngine.syncNow(currentEpochMs(), ponpon::BreakSyncReason::Wake);
        app->lastSyncedBreakPhase = bSnap.phase;
        saveBreakTogether(*app);
        syncBreakTogetherVisuals(*app, bSnap, false);
      }
      return TRUE;

    case WM_DESTROY:
      app->extensionBridge.stop();
      app->missedReminderBadge.destroy();
      app->reminderBubble.destroy();
      app->remindersPanel.destroy();
      app->antiDistractionPanel.destroy();
      app->studyProps.destroy();
      app->breakToast.destroy();
      app->breakSettings.destroy();
      app->breakSignpost.destroy();
      app->contextMenu.destroy();
      app->drawerPanel.destroy();
      app->speechBubble.destroy();
      removeTrayIcon(*app);
      app->renderer.shutdown();
      PostQuitMessage(0);
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HANDLE createFrameWaitableTimer() {
  using CreateWaitableTimerExWFn = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
  auto pCreateWaitableTimerExW = reinterpret_cast<CreateWaitableTimerExWFn>(
      reinterpret_cast<std::uintptr_t>(
          GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW")));
  if (pCreateWaitableTimerExW) {
    HANDLE highRes = pCreateWaitableTimerExW(nullptr, nullptr, kCreateWaitableTimerHighRes, TIMER_ALL_ACCESS);
    if (highRes) return highRes;
  }
  return CreateWaitableTimerW(nullptr, FALSE, nullptr);
}

int computeDesiredFrameFps(const AppState& app, std::chrono::steady_clock::time_point now) {
  const int maxFps = std::max(30, app.renderer.diagnostics().targetFps);
  const float sinceActive = std::chrono::duration<float>(now - app.lastActiveInteraction).count();
  if (sinceActive < 0.65f) return maxFps;

  if (app.pet.isDraggingAny() || app.draggingHouse || app.draggingDrawer || app.draggingSignpost) {
    return maxFps;
  }
  if (app.firstArrival.isActive() ||
      app.contextMenu.isOpen() ||
      app.drawerPanel.isOpen() ||
      app.breakSettings.isOpen() ||
      app.antiDistractionPanel.isOpen() ||
      app.remindersPanel.isOpen() ||
      app.factoryResetDialog.isOpen() ||
      app.breakToast.isVisible() ||
      app.speechBubble.isVisible() ||
      app.reminderBubble.isVisible() ||
      app.arrivalBubble.isVisible() ||
      app.missedReminderBadge.isVisible()) {
    return maxFps;
  }

  const ponpon::SceneSnapshot& s = app.pet.snapshot();
  const ponpon::DrawerVisualState& ds = app.drawer.state();
  if (s.ball.active || s.hasLooseSeed || s.ballGlassImpact.active ||
      ds.repositionPhase != ponpon::DrawerRepositionPhase::Idle ||
      app.pet.hasActiveSeed()) {
    return maxFps;
  }
  if (s.sleepNestAmount > 0.01f && s.sleepNestAmount < 0.99f) {
    return maxFps;
  }
  const float studyAmt = app.pet.studyPropAmount();
  if (studyAmt > 0.01f && studyAmt < 0.99f) {
    return maxFps;
  }

  const ponpon::HamsterState st = app.pet.state();
  if (st == ponpon::HamsterState::Hide &&
      !s.visible && !s.house.visible && !app.drawer.isDesiredVisible() &&
      !app.breakSignpost.isVisible() && s.particleCount == 0) {
    return 8;
  }
  if (st == ponpon::HamsterState::Sleep) {
    return 20;
  }
  if (st == ponpon::HamsterState::Idle && s.particleCount == 0) {
    return 30;
  }
  return maxFps;
}

void waitForNextFrameOrMessage(HANDLE waitTimer, int waitMs) {
  if (waitMs <= 0) return;
  if (waitTimer) {
    LARGE_INTEGER due{};
    due.QuadPart = -10000LL * static_cast<LONGLONG>(waitMs);
    SetWaitableTimer(waitTimer, &due, 0, nullptr, nullptr, FALSE);
    MsgWaitForMultipleObjectsEx(1, &waitTimer, static_cast<DWORD>(waitMs), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  } else {
    MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(waitMs), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  }
}

void ensureSpeechBubbleWindow(AppState& app) {
  if (app.speechBubbleCreated || !app.hwnd) return;
  app.speechBubble.create(app.hInstance, app.hwnd);
  app.speechBubbleCreated = true;
}

void ensureContextMenuWindow(AppState& app) {
  if (app.contextMenuCreated || !app.hwnd) return;
  app.contextMenu.create(app.hInstance, app.hwnd);
  app.contextMenuCreated = true;
}

void ensureStudyPropsWindow(AppState& app) {
  if (app.studyPropsCreated || !app.hwnd) return;
  app.studyProps.create(app.hInstance, app.hwnd);
  app.studyPropsCreated = true;
}

void ensureBreakSettingsWindow(AppState& app) {
  if (app.breakSettingsCreated || !app.hwnd) return;
  ponpon::BreakSettingsCallbacks bcb{};
  bcb.onSaveConfig = [&app](const ponpon::BreakTogetherConfig& cfg, bool startFocusNow) {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.updateConfig(cfg);
    if (startFocusNow) {
      app.breakEngine.startFocus(nowMs, false);
    }
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onPause = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.pause(nowMs);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onResume = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.resume(nowMs);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onStartBreakNow = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.startBreak(nowMs, false, ponpon::BreakSyncReason::Normal);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onStartFocusNow = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.startFocus(nowMs, true);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onSkipPhase = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.skipPhase(nowMs);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onEndSession = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.endSession(nowMs);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  bcb.onClosed = [&app]() { refreshClickThroughFromCursor(app); };
  app.breakSettings.create(app.hInstance, app.hwnd, std::move(bcb));
  app.breakSettingsCreated = true;
}

void ensureBreakToastWindow(AppState& app) {
  if (app.breakToastCreated || !app.hwnd) return;
  ponpon::BreakToastCallbacks tcb{};
  tcb.onStartBreak = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.startBreak(nowMs, false, ponpon::BreakSyncReason::Normal);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  tcb.onStartFocus = [&app]() {
    const int64_t nowMs = currentEpochMs();
    app.breakEngine.startFocus(nowMs, true);
    const ponpon::BreakEngineSnapshot next = app.breakEngine.getSnapshot(nowMs);
    app.lastSyncedBreakPhase = next.phase;
    saveBreakTogether(app);
    syncBreakTogetherVisuals(app, next, false);
  };
  tcb.onDismiss = [&app]() {
    app.breakEngine.dismissNotification();
    saveBreakTogether(app);
  };
  app.breakToast.create(app.hInstance, app.hwnd, std::move(tcb));
  app.breakToastCreated = true;
}

void ensureAntiDistractionPanelWindow(AppState& app) {
  if (app.antiDistractionPanelCreated || !app.hwnd) return;
  ponpon::AntiDistractionPanelCallbacks acb{};
  acb.onUpdateSettings = [&app](const ponpon::AntiDistractionSettings& cfg) {
    app.antiDistraction.updateSettings(cfg);
    app.extensionBridge.setEnabled(cfg.enabled);
    saveAntiDistraction(app);
    const auto snap = enrichAntiDistractionSnapshot(app, currentEpochMs());
    if (!snap.countdown.active && app.speechBubble.isCountdownMode()) {
      app.countdownWasActive = false;
      app.speechBubble.hide();
    }
    app.antiDistractionPanel.updateSnapshot(snap);
  };
  acb.onAddSite = [&app](const std::string& domain, int limitSec, std::string& outErr) {
    const bool ok = app.antiDistraction.addOrUpdateRule(
        domain, limitSec, ponpon::SubdomainMode::Registrable, currentEpochMs(), outErr);
    if (ok) {
      saveAntiDistraction(app);
      app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
    }
    return ok;
  };
  acb.onRemoveSite = [&app](const std::string& domain) {
    if (app.antiDistraction.removeRule(domain)) {
      saveAntiDistraction(app);
      const auto snap = enrichAntiDistractionSnapshot(app, currentEpochMs());
      if (!snap.countdown.active && app.speechBubble.isCountdownMode()) {
        app.countdownWasActive = false;
        app.speechBubble.hide();
      }
      app.antiDistractionPanel.updateSnapshot(snap);
    }
  };
  acb.onToggleSite = [&app](const std::string& domain) {
    if (app.antiDistraction.toggleRuleEnabled(domain)) {
      saveAntiDistraction(app);
      app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
    }
  };
  acb.onAddBonus = [&app](const std::string& domain, int extraSec) {
    if (app.antiDistraction.addBonusTime(domain, extraSec, currentEpochMs())) {
      saveAntiDistraction(app);
      const auto snap = enrichAntiDistractionSnapshot(app, currentEpochMs());
      if (!snap.countdown.active && app.speechBubble.isCountdownMode()) {
        app.countdownWasActive = false;
        app.speechBubble.hide();
      }
      app.antiDistractionPanel.updateSnapshot(snap);
    }
  };
  acb.onResetToday = [&app]() {
    app.antiDistraction.resetTodayUsage(currentEpochMs());
    saveAntiDistraction(app);
    app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
  };
  acb.onTestNudge = [&app]() {
    const int64_t nowMs = currentEpochMs();
    const auto ev = app.antiDistraction.triggerTestNudge(nowMs);
    applyAntiDistractionEvents(app, ev, nowMs);
  };
  acb.onStartPairing = [&app]() {
    const int64_t nowMs = currentEpochMs();
    int64_t expiresAtMs = 0;
    app.extensionBridge.startPairingSession(nowMs, expiresAtMs);
    app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, nowMs));
  };
  acb.onDisconnectExtension = [&app]() {
    app.extensionBridge.disconnectAndRevoke();
    app.antiDistraction.setBridgeAuth("", "");
    saveAntiDistraction(app);
    app.antiDistractionPanel.updateSnapshot(enrichAntiDistractionSnapshot(app, currentEpochMs()));
  };
  acb.onClosed = [&app]() { refreshClickThroughFromCursor(app); };
  app.antiDistractionPanel.create(app.hInstance, app.hwnd, std::move(acb));
  app.antiDistractionPanelCreated = true;
}

void ensureRemindersPanelWindow(AppState& app) {
  if (app.remindersPanelCreated || !app.hwnd) return;
  ponpon::RemindersPanelCallbacks rcb{};
  rcb.onCreate = [&app](const ponpon::ReminderDraft& draft, std::string& outErr) {
    const bool ok = app.reminders.createReminder(draft, currentEpochMs(), outErr);
    if (ok) {
      saveReminders(app);
      app.remindersPanel.updateSnapshot(app.reminders.snapshot());
    }
    return ok;
  };
  rcb.onUpdate = [&app](const std::string& id, const ponpon::ReminderDraft& draft, std::string& outErr) {
    const bool ok = app.reminders.updateReminder(id, draft, currentEpochMs(), outErr);
    if (ok) {
      saveReminders(app);
      app.remindersPanel.updateSnapshot(app.reminders.snapshot());
    }
    return ok;
  };
  rcb.onDelete = [&app](const std::string& id) {
    if (app.reminders.deleteReminder(id)) {
      saveReminders(app);
      app.remindersPanel.updateSnapshot(app.reminders.snapshot());
    }
  };
  rcb.onToggleDesktopNotifications = [&app](bool enabled) {
    app.reminders.setDesktopNotificationsEnabled(enabled);
    saveReminders(app);
    app.remindersPanel.updateSnapshot(app.reminders.snapshot());
  };
  rcb.onAcknowledgeMissed = [&app](const std::string& id) {
    if (app.reminders.acknowledgeMissed(id)) {
      saveReminders(app);
      app.remindersPanel.updateSnapshot(app.reminders.snapshot());
    }
  };
  rcb.onClosed = [&app]() { refreshClickThroughFromCursor(app); };
  app.remindersPanel.create(app.hInstance, app.hwnd, std::move(rcb));
  app.remindersPanelCreated = true;
}

void ensureReminderBubbleWindow(AppState& app) {
  if (app.reminderBubbleCreated || !app.hwnd) return;
  app.reminderBubble.create(app.hInstance, app.hwnd, [&app](const std::string& bubbleId) {
    if (app.reminders.dismissBubble(bubbleId)) {
      saveReminders(app);
      if (app.remindersPanel.isOpen()) {
        app.remindersPanel.updateSnapshot(app.reminders.snapshot());
      }
    }
  });
  app.reminderBubbleCreated = true;
}

void ensureMissedReminderBadgeWindow(AppState& app) {
  if (app.missedReminderBadgeCreated || !app.hwnd) return;
  app.missedReminderBadge.create(app.hInstance, app.hwnd, [&app](const std::string& id) {
    if (app.reminders.acknowledgeMissed(id)) {
      saveReminders(app);
      if (app.remindersPanel.isOpen()) {
        app.remindersPanel.updateSnapshot(app.reminders.snapshot());
      }
    }
  });
  app.missedReminderBadgeCreated = true;
}

void ensureArrivalBubbleWindow(AppState& app) {
  if (app.arrivalBubbleCreated || !app.hwnd) return;
  app.arrivalBubble.create(
      app.hInstance,
      app.hwnd,
      [&app]() {
        if (app.pet.feedingPhase() == ponpon::FeedingPhase::Eating && !app.eatingBubbleDismissed) {
          app.eatingBubbleDismissed = true;
          app.arrivalBubble.hide();
          return;
        }
        const auto patches = app.firstArrival.dismissCurrentBubble();
        if (!patches.empty()) {
          applyFirstArrivalPatches(app, patches, currentEpochMs());
        }
        app.arrivalBubble.hide();
      },
      [&app](bool hovering) {
        app.arrivalBubbleHovered = hovering;
      });
  app.arrivalBubbleCreated = true;
}

void ensureFactoryResetDialogWindow(AppState& app) {
  if (app.factoryResetDialogCreated || !app.hwnd) return;
  app.factoryResetDialog.create(
      app.hInstance,
      app.hwnd,
      [&app]() {
        performFactoryReset(app);
      },
      [&app]() {
        refreshClickThroughFromCursor(app);
      });
  app.factoryResetDialogCreated = true;
}

void ensureDrawerPanelWindow(AppState& app) {
  if (app.drawerPanelCreated || !app.hwnd) return;
  ponpon::DrawerPanelCallbacks cb{};
  cb.utf8ToWide = utf8ToWide;
  cb.onOpenEntry = [&app](size_t idx) {
    if (const ponpon::FileDrawerEntry* e = app.drawer.entryAt(idx)) {
      const std::wstring wp = utf8ToWide(e->pathUtf8);
      if (!wp.empty()) {
        ShellExecuteW(nullptr, L"open", wp.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      }
    }
  };
  cb.onRevealEntry = [&app](size_t idx) {
    if (const ponpon::FileDrawerEntry* e = app.drawer.entryAt(idx)) {
      const std::wstring wp = utf8ToWide(e->pathUtf8);
      if (!wp.empty()) {
        const std::wstring args = L"/select,\"" + wp + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
      }
    }
  };
  cb.onRemoveEntry = [&app](size_t idx) {
    if (app.drawer.removeAt(idx)) {
      saveFileDrawer(app);
      app.drawer.triggerBounce(0.45f);
      if (app.drawer.count() == 0) {
        hideDrawerSmoothlyIfEmpty(app);
      }
      showSpeechBubble(app, L"Removed from drawer", false);
    }
  };
  cb.onClearMissing = [&app]() {
    if (app.drawer.clearMissing() > 0) {
      saveFileDrawer(app);
      hideDrawerSmoothlyIfEmpty(app);
    }
  };
  cb.onResetPosition = [&app]() {
    const ponpon::SceneSnapshot& s = app.pet.snapshot();
    app.hasCustomDrawerPos = false;
    app.drawer.resetLayout(
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        s.scale * std::max(1.0f, s.dpiScale),
        s.house.x,
        s.house.visible);
    saveAppSettings(app);
  };
  cb.onHideDrawer = [&app]() {
    const ponpon::SceneSnapshot& s = app.pet.snapshot();
    app.drawer.setVisible(
        false,
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        s.scale * std::max(1.0f, s.dpiScale),
        s.house.x,
        s.house.visible,
        false);
    saveAppSettings(app);
  };
  cb.onDropFiles = [&app](HDROP hDrop) {
    handleDroppedFiles(app, hDrop);
  };
  cb.onDragOutFinished = [&app](size_t, bool dropped) {
    if (dropped) {
      showSpeechBubble(app, L"Shared a copy!", false, 2200);
    }
    refreshClickThroughFromCursor(app);
  };
  cb.onClosed = [&app]() {
    hideDrawerSmoothlyIfEmpty(app);
    refreshClickThroughFromCursor(app);
  };
  app.drawerPanel.create(app.hInstance, app.hwnd, &app.drawer, std::move(cb));
  app.drawerPanelCreated = true;
}

} // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
  // Enable Per-Monitor DPI awareness so Direct3D pixels match physical screen crisply
  if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
    SetProcessDPIAware();
  }

  HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, kMutexName);
  if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    writeLogLine(L"[Startup] Existing instance detected; exiting.");
    CloseHandle(instanceMutex);
    return 0;
  }

  struct OleGuard {
    bool active = false;
    OleGuard() : active(SUCCEEDED(OleInitialize(nullptr))) {}
    ~OleGuard() {
      if (active) OleUninitialize();
    }
    OleGuard(const OleGuard&) = delete;
    OleGuard& operator=(const OleGuard&) = delete;
  } oleGuard;

  AppState app;
  g_app = &app;
  app.taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

  const RECT wa = queryPrimaryWorkArea();
  app.workLeft = wa.left;
  app.workTop = wa.top;
  app.workWidth = std::clamp<int>(wa.right - wa.left, 320, 16384);
  app.workHeight = std::clamp<int>(wa.bottom - wa.top, 240, 16384);

  // Do NOT set CS_DBLCLKS so rapid triple-clicking reliably sends three WM_LBUTTONDOWN messages
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = overlayWndProc;
  wc.hInstance = hInstance;
  wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kWindowClassName;
  app.appIcon = wc.hIcon;

  if (!RegisterClassExW(&wc)) {
    MessageBoxW(nullptr, L"Failed to register Ponpon overlay window class.", L"Ponpon Native", MB_ICONERROR);
    g_app = nullptr;
    if (instanceMutex) CloseHandle(instanceMutex);
    return 1;
  }

  const DWORD exStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
  HWND hwnd = CreateWindowExW(
      exStyle,
      kWindowClassName,
      L"Ponpon",
      WS_POPUP,
      app.workLeft,
      app.workTop,
      app.workWidth,
      app.workHeight,
      nullptr,
      nullptr,
      hInstance,
      nullptr);

  if (!hwnd) {
    MessageBoxW(nullptr, L"Failed to create Ponpon DirectComposition overlay window.", L"Ponpon Native", MB_ICONERROR);
    g_app = nullptr;
    if (instanceMutex) CloseHandle(instanceMutex);
    return 1;
  }

  app.hInstance = hInstance;
  app.hwnd = hwnd;
  DragAcceptFiles(hwnd, TRUE);
  // Secondary overlay/panel windows are created lazily on first use (ensure*Window helpers).
  // BreakSignpostWindow renders into a premultiplied BGRA CPU buffer composited by
  // Dx11Renderer strictly between the wooden house and the file drawer / Ponpon.

  const float dpiScale = queryWindowDpiScale(hwnd);
  app.pet.initialize(
      static_cast<float>(app.workWidth),
      static_cast<float>(app.workHeight),
      dpiScale);
  app.petInitialized = true;

  loadFileDrawer(app);
  {
    const PersistedSettings saved = loadAppSettings();
    app.startWithWindows = saved.startWithWindows;
    syncWindowsStartupSetting(app.startWithWindows);
    app.pet.setScale(saved.scale);
    app.pet.setPosePreference(saved.posePref);
    app.pet.setHouseVisible(saved.houseVisible);
    if (saved.hasHouseNormX) {
      app.hasCustomHouseNormX = true;
      app.customHouseNormX = saved.houseNormX;
      app.pet.setHouseX(saved.houseNormX * static_cast<float>(app.workWidth));
    }

    const ponpon::SceneSnapshot& s = app.pet.snapshot();
    const float es = s.scale * std::max(1.0f, s.dpiScale);
    app.drawer.initialize(
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        es,
        s.house.x,
        s.house.visible);
    if (saved.hasDrawerPos) {
      app.hasCustomDrawerPos = true;
      app.customDrawerNormX = saved.drawerNormX;
      app.customDrawerNormY = saved.drawerNormY;
      app.drawer.setManualPosition(
          saved.drawerNormX * static_cast<float>(app.workWidth),
          saved.drawerNormY * static_cast<float>(app.workHeight),
          static_cast<float>(app.workWidth),
          static_cast<float>(app.workHeight),
          s.floorY,
          es);
    }
    const bool showDrawerAtStart = (app.drawer.count() > 0) && saved.drawerVisible;
    app.drawer.setVisible(
        showDrawerAtStart,
        s.x,
        s.floorY,
        static_cast<float>(app.workWidth),
        static_cast<float>(app.workHeight),
        es,
        s.house.x,
        s.house.visible,
        true);

    loadBreakTogether(app);
    const ponpon::BreakEngineSnapshot bSnap = app.breakEngine.syncNow(currentEpochMs(), ponpon::BreakSyncReason::Restart);
    app.lastSyncedBreakPhase = bSnap.phase;
    syncBreakTogetherVisuals(app, bSnap, true);

    loadFirstArrival(app);
    loadAntiDistraction(app);
    loadReminders(app);
    app.extensionBridge.start(app.antiDistraction.bridgeToken(), app.antiDistraction.pairedExtensionId());
  }

  if (!app.renderer.initialize(hwnd, app.workWidth, app.workHeight)) {
    const std::wstring err = app.renderer.diagnostics().lastError.empty()
        ? L"Direct3D 11 initialization failed."
        : app.renderer.diagnostics().lastError;
    writeLogLine(L"[Startup] Init failed: " + err);
    MessageBoxW(hwnd, err.c_str(), L"Ponpon Native - Direct3D 11 Error", MB_ICONERROR);
    app.renderer.shutdown();
    DestroyWindow(hwnd);
    g_app = nullptr;
    if (instanceMutex) CloseHandle(instanceMutex);
    return 1;
  }

  addTrayIcon(app);

  {
    const auto& d = app.renderer.diagnostics();
    wchar_t logBuf[512] = {};
    _snwprintf_s(
        logBuf,
        std::size(logBuf),
        static_cast<size_t>(-1),
        L"[Startup] %dx%d dpiScale=%.2f adapter=%ls shaderInit=%.1fms cache=%ls",
        app.workWidth,
        app.workHeight,
        dpiScale,
        d.adapterName.c_str(),
        d.shaderCompileMs,
        d.shaderCacheHit ? L"HIT" : L"MISS");
    writeLogLine(logBuf);
  }

  // Render first frame before showing window so Ponpon appears immediately with zero flash
  app.lastTick = std::chrono::steady_clock::now();
  stepAndRender(app, false);
  app.renderer.commitComposition();
  SetWindowPos(
      hwnd,
      HWND_TOPMOST,
      app.workLeft,
      app.workTop,
      app.workWidth,
      app.workHeight,
      SWP_SHOWWINDOW | SWP_NOACTIVATE);
  ShowWindow(hwnd, SW_SHOWNOACTIVATE);
  app.renderer.commitComposition();
  UpdateWindow(hwnd);

  HANDLE frameTimer = createFrameWaitableTimer();
  auto nextFrameDeadline = std::chrono::steady_clock::now();

  MSG msg{};
  while (true) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        saveReminders(app);
        saveAntiDistraction(app);
        saveBreakTogether(app);
        saveAppSettings(app);
        app.extensionBridge.stop();
        app.factoryResetDialog.destroy();
        app.arrivalBubble.destroy();
        app.missedReminderBadge.destroy();
        app.reminderBubble.destroy();
        app.remindersPanel.destroy();
        app.antiDistractionPanel.destroy();
        app.studyProps.destroy();
        app.breakToast.destroy();
        app.breakSettings.destroy();
        app.breakSignpost.destroy();
        app.contextMenu.destroy();
        app.drawerPanel.destroy();
        app.speechBubble.destroy();
        removeTrayIcon(app);
        if (frameTimer) CloseHandle(frameTimer);
        app.renderer.shutdown();
        if (IsWindow(hwnd)) {
          DestroyWindow(hwnd);
        }
        g_app = nullptr;
        if (instanceMutex) CloseHandle(instanceMutex);
        return static_cast<int>(msg.wParam);
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }

    const auto now = std::chrono::steady_clock::now();
    const int targetFps = computeDesiredFrameFps(app, now);
    const auto frameInterval = std::chrono::microseconds(1000000 / targetFps);

    if (now >= nextFrameDeadline) {
      stepAndRender(app);
      const int nextFps = computeDesiredFrameFps(app, now);
      nextFrameDeadline = now + std::chrono::microseconds(1000000 / nextFps);
    } else {
      const auto maxDeadline = now + frameInterval;
      if (nextFrameDeadline > maxDeadline) {
        // Wake immediately if state transitioned from idle/hidden back to active 60 FPS
        nextFrameDeadline = maxDeadline;
      }
      const auto remainMs = std::chrono::duration_cast<std::chrono::milliseconds>(nextFrameDeadline - now).count();
      if (remainMs > 0) {
        waitForNextFrameOrMessage(frameTimer, static_cast<int>(remainMs));
      } else {
        Sleep(1);
      }
    }
  }
}
