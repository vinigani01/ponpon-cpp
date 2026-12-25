#include "win_anti_distraction_ui.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <vector>

#include "win_theme.hpp"

namespace ponpon {
namespace {

constexpr wchar_t kAntiDistractionClass[] = L"PonponAntiDistractionWnd";

struct AdArgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

// Shared Electron warm cream parchment & honey-amber palette
constexpr AdArgb kSurface = ui::asColor<AdArgb>(ui::kCreamCard);
constexpr AdArgb kSurfaceHeader = ui::asColor<AdArgb>(ui::kHeaderTint);
constexpr AdArgb kSurfaceCard = ui::asColor<AdArgb>(ui::kSubCard);
constexpr AdArgb kSurfaceInput = ui::asColor<AdArgb>(ui::kInputBg);
constexpr AdArgb kSurfaceSel = ui::asColor<AdArgb>(ui::kSoftAmber);
constexpr AdArgb kBorderRim = ui::asColor<AdArgb>(ui::kBorder);
constexpr AdArgb kBorderSubtle = ui::asColor<AdArgb>(ui::kBorderSubtle);
constexpr AdArgb kDivider = ui::asColor<AdArgb>(ui::kDivider);
constexpr AdArgb kHoverBg = ui::asColor<AdArgb>(ui::kHoverTint);
constexpr AdArgb kHoverStrongBg = ui::asColor<AdArgb>(ui::kHoverStrong);
constexpr AdArgb kSwitchOff = ui::asColor<AdArgb>(ui::kSwitchOff);
constexpr AdArgb kSwitchOffHover = ui::asColor<AdArgb>(ui::kSwitchOffHover);
constexpr AdArgb kTrackBg = ui::asColor<AdArgb>(ui::kTrackBg);
constexpr AdArgb kAmber = ui::asColor<AdArgb>(ui::kAmber);
constexpr AdArgb kAmberHover = ui::asColor<AdArgb>(ui::kAmberHover);
constexpr AdArgb kAmberBorder = ui::asColor<AdArgb>(ui::kAmberBorder);
constexpr AdArgb kAmberIcon = ui::asColor<AdArgb>(ui::kIconShield);
constexpr AdArgb kSage = ui::asColor<AdArgb>(ui::kEmerald);
constexpr AdArgb kCoral = ui::asColor<AdArgb>(ui::kRed);
constexpr AdArgb kCoralDot = ui::asColor<AdArgb>(ui::kCoralDot);
constexpr AdArgb kCoralBg = ui::asColor<AdArgb>(ui::kRedBg);
constexpr AdArgb kCoralBorder = ui::asColor<AdArgb>(ui::kRedBorder);
constexpr AdArgb kInkPrimary = ui::asColor<AdArgb>(ui::kInkPrimary);
constexpr AdArgb kInkMuted = ui::asColor<AdArgb>(ui::kInkMuted);
constexpr AdArgb kInkDim = ui::asColor<AdArgb>(ui::kInkDim);
constexpr AdArgb kWhite = ui::asColor<AdArgb>(ui::kWhite);

float clampfA(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float sdRoundedBoxA(float px, float py, float cx, float cy, float hw, float hh, float r) {
  const float rr = std::min(r, std::min(hw, hh));
  const float qx = std::abs(px - cx) - (hw - rr);
  const float qy = std::abs(py - cy) - (hh - rr);
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - rr;
}

std::wstring utf8ToW(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

std::string wToUtf8(const std::wstring& s) {
  if (s.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

int parseDigits(const std::wstring& ws, int lo, int hi) {
  if (ws.empty()) return 0;
  int v = 0;
  for (wchar_t ch : ws) {
    if (ch >= L'0' && ch <= L'9') {
      v = v * 10 + static_cast<int>(ch - L'0');
    }
  }
  return std::clamp(v, lo, hi);
}

HFONT makeFont(int pxHeight, int weight) {
  HFONT f = CreateFontW(
      -pxHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Variable Text");
  if (!f) {
    f = CreateFontW(
        -pxHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  }
  return f;
}

int measureTextW(const std::wstring& txt, int pxHeight, int weight) {
  if (txt.empty()) return 0;
  HDC screen = GetDC(nullptr);
  if (!screen) return 0;
  HFONT f = makeFont(pxHeight, weight);
  HGDIOBJ oldF = f ? SelectObject(screen, f) : nullptr;
  SIZE sz{};
  GetTextExtentPoint32W(screen, txt.c_str(), static_cast<int>(txt.size()), &sz);
  if (oldF) SelectObject(screen, oldF);
  if (f) DeleteObject(f);
  ReleaseDC(nullptr, screen);
  return sz.cx;
}

struct AdDib {
  int w = 0;
  int h = 0;
  HDC memDc = nullptr;
  HBITMAP dib = nullptr;
  HGDIOBJ oldBmp = nullptr;
  uint32_t* px = nullptr;

  AdDib(int width, int height) : w(width), h(height) {
    if (w <= 0 || h <= 0) return;
    HDC screen = GetDC(nullptr);
    memDc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits) {
      oldBmp = SelectObject(memDc, dib);
      px = static_cast<uint32_t*>(bits);
      std::memset(px, 0, static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    }
  }

  ~AdDib() {
    if (memDc) {
      if (oldBmp) SelectObject(memDc, oldBmp);
      if (dib) DeleteObject(dib);
      DeleteDC(memDc);
    }
  }

  bool valid() const { return px && memDc; }

  void blendPixel(int x, int y, AdArgb c, float aMul) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const float sa = (static_cast<float>(c.a) / 255.0f) * clampfA(aMul, 0.0f, 1.0f);
    if (sa <= 0.001f) return;
    const float sr = (static_cast<float>(c.r) / 255.0f) * sa;
    const float sg = (static_cast<float>(c.g) / 255.0f) * sa;
    const float sb = (static_cast<float>(c.b) / 255.0f) * sa;
    uint32_t& dst = px[y * w + x];
    const float da = static_cast<float>((dst >> 24) & 0xFFu) / 255.0f;
    const float dr = static_cast<float>((dst >> 16) & 0xFFu) / 255.0f;
    const float dg = static_cast<float>((dst >> 8) & 0xFFu) / 255.0f;
    const float db = static_cast<float>(dst & 0xFFu) / 255.0f;
    const float inv = 1.0f - sa;
    const uint32_t oa = static_cast<uint32_t>(std::lround(clampfA(sa + da * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t or_ = static_cast<uint32_t>(std::lround(clampfA(sr + dr * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t og = static_cast<uint32_t>(std::lround(clampfA(sg + dg * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t ob = static_cast<uint32_t>(std::lround(clampfA(sb + db * inv, 0.0f, 1.0f) * 255.0f));
    dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
  }

  void fillRR(float x, float y, float rw, float rh, float rad, AdArgb fill, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxA(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        const float cov = clampfA(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, fill, cov * aMul);
      }
    }
  }

  void fillRRBorder(float x, float y, float rw, float rh, float rad, float bw, AdArgb fill, AdArgb border) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - bw - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - bw - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + bw + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + bw + 2.0f)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxA(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        const float fillCov = clampfA(0.5f - d, 0.0f, 1.0f);
        if (fillCov > 0.002f) blendPixel(pxI, py, fill, fillCov);
        const float ring = clampfA(0.5f - (std::abs(d + bw * 0.5f) - bw * 0.5f), 0.0f, 1.0f);
        if (ring > 0.002f) blendPixel(pxI, py, border, ring);
      }
    }
  }

  void drawCard(float x, float y, float rw, float rh, float rad, float shadowSpread) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - shadowSpread)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - shadowSpread * 0.7f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + shadowSpread)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + shadowSpread)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxA(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        if (d > 0.0f && d < shadowSpread) {
          const float ds = sdRoundedBoxA(pxI + 0.5f, py - 3.0f + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
          if (ds > 0.0f && ds < shadowSpread) {
            const float u = 1.0f - ds / shadowSpread;
            blendPixel(pxI, py, AdArgb{ui::kShadowR, ui::kShadowG, ui::kShadowB, 72}, u * u * u);
          }
        }
        const float fillCov = clampfA(0.5f - d, 0.0f, 1.0f);
        if (fillCov > 0.002f) blendPixel(pxI, py, kSurface, fillCov);
        const float ring = clampfA(0.5f - (std::abs(d + 0.6f) - 0.6f), 0.0f, 1.0f);
        if (ring > 0.002f) blendPixel(pxI, py, kBorderRim, ring);
      }
    }
  }

  void drawLine(float x0, float y0, float x1, float y1, float thick, AdArgb col, float aMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 2.0f)));
    for (int py = minY; py <= maxY; ++py) {
      for (int pxI = minX; pxI <= maxX; ++pxI) {
        const float px = pxI + 0.5f;
        const float pyf = py + 0.5f;
        const float t = len2 > 1e-6f ? clampfA(((px - x0) * dx + (pyf - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
        const float d = std::hypot(px - (x0 + dx * t), pyf - (y0 + dy * t)) - halfT;
        const float cov = clampfA(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, col, cov * aMul);
      }
    }
  }

  void drawShieldCheck(float cx, float cy, float u, float t, AdArgb col) {
    fillCircle(cx, cy, u * 0.46f, col, 0.14f);
    drawLine(cx, cy - u * 0.68f, cx + u * 0.56f, cy - u * 0.42f, t, col);
    drawLine(cx, cy - u * 0.68f, cx - u * 0.56f, cy - u * 0.42f, t, col);
    drawLine(cx - u * 0.56f, cy - u * 0.42f, cx - u * 0.48f, cy + u * 0.16f, t, col);
    drawLine(cx + u * 0.56f, cy - u * 0.42f, cx + u * 0.48f, cy + u * 0.16f, t, col);
    drawLine(cx - u * 0.48f, cy + u * 0.16f, cx, cy + u * 0.68f, t, col);
    drawLine(cx + u * 0.48f, cy + u * 0.16f, cx, cy + u * 0.68f, t, col);
    drawLine(cx - u * 0.22f, cy + u * 0.02f, cx - u * 0.04f, cy + u * 0.20f, t, col);
    drawLine(cx - u * 0.04f, cy + u * 0.20f, cx + u * 0.26f, cy - u * 0.16f, t, col);
  }

  void fillCircle(float cx, float cy, float r, AdArgb col, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 2.0f)));
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = std::hypot(pxI + 0.5f - cx, py + 0.5f - cy) - r;
        const float cov = clampfA(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, col, cov * aMul);
      }
    }
  }

  void fillRect(int x0, int y0, int x1, int y1, AdArgb col) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(w, x1);
    y1 = std::min(h, y1);
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        blendPixel(x, y, col, 1.0f);
      }
    }
  }

  void drawText(const std::wstring& txt, RECT rc, int pxH, int weight, AdArgb col, UINT flags) {
    const int tw = rc.right - rc.left;
    const int th = rc.bottom - rc.top;
    if (tw <= 0 || th <= 0 || txt.empty()) return;
    const int sw = tw * 2;
    const int sh = th * 2;
    HDC screen = GetDC(nullptr);
    HDC tdc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sw;
    bmi.bmiHeader.biHeight = -sh;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(tdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
      if (bmp) DeleteObject(bmp);
      DeleteDC(tdc);
      return;
    }
    auto* tpx = static_cast<uint32_t*>(bits);
    std::memset(tpx, 0, static_cast<size_t>(sw) * static_cast<size_t>(sh) * 4);
    HGDIOBJ oldB = SelectObject(tdc, bmp);
    HFONT f = makeFont(std::max(12, pxH * 2), weight);
    HGDIOBJ oldF = f ? SelectObject(tdc, f) : nullptr;
    SetBkMode(tdc, TRANSPARENT);
    SetTextColor(tdc, RGB(255, 255, 255));
    RECT local{0, 0, sw, sh};
    DrawTextW(tdc, txt.c_str(), static_cast<int>(txt.size()), &local, flags | DT_NOPREFIX);
    if (oldF) SelectObject(tdc, oldF);
    if (f) DeleteObject(f);
    SelectObject(tdc, oldB);
    for (int y = 0; y < th; ++y) {
      const int sy = y * 2;
      for (int x = 0; x < tw; ++x) {
        const int sx = x * 2;
        uint32_t sum = 0;
        for (int dy = 0; dy < 2; ++dy) {
          for (int dx = 0; dx < 2; ++dx) {
            const uint32_t p = tpx[(sy + dy) * sw + (sx + dx)];
            const uint32_t r = (p >> 16) & 0xFFu;
            const uint32_t g = (p >> 8) & 0xFFu;
            const uint32_t b = p & 0xFFu;
            sum += (r * 30u + g * 59u + b * 11u) / 100u;
          }
        }
        const float lum = static_cast<float>(sum) * 0.25f;
        if (lum > 1.5f) {
          blendPixel(rc.left + x, rc.top + y, col, lum / 255.0f);
        }
      }
    }
    DeleteObject(bmp);
    DeleteDC(tdc);
  }

  void present(HWND hwnd, int x, int y) {
    if (!hwnd || !valid()) return;
    HDC screen = GetDC(nullptr);
    POINT dst{x, y};
    SIZE sz{w, h};
    POINT src{0, 0};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, screen, &dst, &sz, memDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screen);
  }
};

enum AdCtrlId : int {
  kIdClose = 1,
  kIdPair = 2,
  kIdCopyCode = 3,
  kIdUnpair = 4,
  kIdToggleEnabled = 5,
  kIdToggleAutoClose = 6,
  kIdCdMinus = 7,
  kIdCdPlus = 8,
  kIdFreqOnce = 9,
  kIdFreqRepeat = 10,
  kIdCoolMinus = 11,
  kIdCoolPlus = 12,
  kIdInputDomain = 13,
  kIdInputHours = 14,
  kIdInputMins = 15,
  kIdAddSite = 16,
  kIdRuleToggle = 40,
  kIdRuleBonus = 41,
  kIdRuleRemove = 42,
  kIdResetToday = 50,
  kIdDone = 52,
};

} // namespace

AntiDistractionPanelWindow::~AntiDistractionPanelWindow() {
  destroy();
}

bool AntiDistractionPanelWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    AntiDistractionPanelCallbacks callbacks) {
  if (hwnd_) return true;
  cb_ = std::move(callbacks);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = AntiDistractionPanelWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kAntiDistractionClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kAntiDistractionClass,
      L"Ponpon Anti-Distraction",
      WS_POPUP,
      0, 0, winW_, winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void AntiDistractionPanelWindow::destroy() {
  if (hwnd_) {
    KillTimer(hwnd_, caretTimerId_);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
}

void AntiDistractionPanelWindow::computeLayout() {
  const float s = dpiScale_;
  lastWorkArea_ = RECT{anchor_.workLeft, anchor_.workTop, anchor_.workRight, anchor_.workBottom};
  const int pad = static_cast<int>(std::lround(14.0f * s));
  cardW_ = static_cast<int>(std::lround(ui::kPanelWidth * s));
  cardH_ = static_cast<int>(std::lround(ui::kPanelHeight * s));
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2;
  cardX_ = pad;
  cardY_ = pad;

  const ui::PanelPos pos = ui::computeAbovePonponRect(anchor_, cardX_, cardY_, cardW_, cardH_);
  posX_ = pos.x;
  posY_ = pos.y;
}

void AntiDistractionPanelWindow::openNear(
    const ui::PanelAnchor& anchor,
    const AntiDistractionSnapshot& snap) {
  if (!hwnd_) return;
  anchor_ = anchor;
  dpiScale_ = std::max(1.0f, anchor.dpiScale);
  snap_ = snap;
  errorText_.clear();
  focusedField_ = 0;
  caretOn_ = true;
  copiedFlash_ = false;
  hoveredId_ = -1;
  hoveredRule_ = -1;
  computeLayout();
  open_ = true;
  openedAt_ = std::chrono::steady_clock::now();
  render();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  SetTimer(hwnd_, caretTimerId_, 530, nullptr);
}

void AntiDistractionPanelWindow::updateSnapshot(const AntiDistractionSnapshot& snap) {
  if (!open_ || !hwnd_) return;
  const bool changed =
      snap.activeDomain != snap_.activeDomain ||
      snap.browserFocused != snap_.browserFocused ||
      snap.extensionPaired != snap_.extensionPaired ||
      snap.extensionConnected != snap_.extensionConnected ||
      snap.pairingCode != snap_.pairingCode ||
      snap.activeBrowserName != snap_.activeBrowserName ||
      snap.settings.enabled != snap_.settings.enabled ||
      snap.settings.autoCloseEnabled != snap_.settings.autoCloseEnabled ||
      snap.settings.autoCloseCountdownSec != snap_.settings.autoCloseCountdownSec ||
      snap.settings.frequency != snap_.settings.frequency ||
      snap.settings.cooldownMinutes != snap_.settings.cooldownMinutes ||
      snap.rules.size() != snap_.rules.size() ||
      (snap.totalTrackedTodayMs / 1000) != (snap_.totalTrackedTodayMs / 1000);
  snap_ = snap;
  if (changed) render();
}

void AntiDistractionPanelWindow::close() {
  if (!open_) return;
  open_ = false;
  hoveredId_ = -1;
  hoveredRule_ = -1;
  if (hwnd_) {
    KillTimer(hwnd_, caretTimerId_);
    ShowWindow(hwnd_, SW_HIDE);
  }
  if (cb_.onClosed) cb_.onClosed();
}

void AntiDistractionPanelWindow::submitNewSite() {
  const std::string raw = wToUtf8(inputText_);
  const int hrs = parseDigits(limitHoursText_, 0, 23);
  const int mins = parseDigits(limitMinsText_, 0, 59);
  const int limitSec = hrs * 3600 + mins * 60;
  std::string err;
  if (cb_.onAddSite && cb_.onAddSite(raw, limitSec, err)) {
    inputText_.clear();
    errorText_.clear();
    focusedField_ = 0;
  } else {
    errorText_ = err.empty() ? L"Enter a valid site like youtube.com" : utf8ToW(err);
  }
  render();
}

void AntiDistractionPanelWindow::copyPairingCodeToClipboard() {
  if (snap_.pairingCode.empty()) return;
  const std::wstring codeW = utf8ToW(snap_.pairingCode);
  if (!OpenClipboard(hwnd_)) return;
  EmptyClipboard();
  const size_t bytes = (codeW.size() + 1) * sizeof(wchar_t);
  HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (hMem) {
    void* p = GlobalLock(hMem);
    if (p) {
      std::memcpy(p, codeW.c_str(), bytes);
      GlobalUnlock(hMem);
      SetClipboardData(CF_UNICODETEXT, hMem);
    } else {
      GlobalFree(hMem);
    }
  }
  CloseClipboard();
  copiedFlash_ = true;
  render();
}

void AntiDistractionPanelWindow::pasteFromClipboard() {
  if (!OpenClipboard(hwnd_)) return;
  HANDLE hData = GetClipboardData(CF_UNICODETEXT);
  if (hData) {
    const auto* txt = static_cast<const wchar_t*>(GlobalLock(hData));
    if (txt) {
      if (focusedField_ == 0) {
        for (size_t i = 0; txt[i] != L'\0' && inputText_.size() < 120; ++i) {
          if (txt[i] >= 32 && txt[i] != L'\r' && txt[i] != L'\n') {
            inputText_.push_back(txt[i]);
          }
        }
      } else {
        std::wstring& target = (focusedField_ == 1) ? limitHoursText_ : limitMinsText_;
        for (size_t i = 0; txt[i] != L'\0' && target.size() < 2; ++i) {
          if (txt[i] >= L'0' && txt[i] <= L'9') {
            target.push_back(txt[i]);
          }
        }
      }
      GlobalUnlock(hData);
      errorText_.clear();
    }
  }
  CloseClipboard();
  render();
}

void AntiDistractionPanelWindow::render() {
  hits_.clear();
  AdDib c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const int fBody = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);
  const int fTiny = ui::fontCaption(s);
  const int padX = static_cast<int>(std::lround(14.0f * s));
  const int xL = cardX_ + padX;
  const int xR = cardX_ + cardW_ - padX;
  const int innerW = xR - xL;

  c.drawCard(static_cast<float>(cardX_), static_cast<float>(cardY_), static_cast<float>(cardW_), static_cast<float>(cardH_), 14.0f * s, 12.0f * s);

  // Warm Electron header tint strip
  c.fillRR(
      static_cast<float>(cardX_ + 2),
      static_cast<float>(cardY_ + 2),
      static_cast<float>(cardW_ - 4),
      static_cast<float>(40.0f * s),
      12.0f * s,
      kSurfaceHeader);
  c.fillRect(cardX_ + 2, cardY_ + static_cast<int>(std::lround(41.0f * s)), cardX_ + cardW_ - 2, cardY_ + static_cast<int>(std::lround(42.0f * s)), kDivider);

  auto addHit = [&](const RECT& rc, int id, int rIdx = -1) { hits_.push_back({rc, id, rIdx}); };
  auto drawPill = [&](int x, int y, int w, int h, const std::wstring& lbl, int id, bool sel, bool accent = false, float radius = 6.0f) {
    RECT rc{x, y, x + w, y + h};
    const bool hov = (hoveredId_ == id && hoveredRule_ == -1);
    AdArgb bg = sel ? (accent ? kAmber : kSurfaceSel) : (hov ? kHoverStrongBg : kSurfaceCard);
    if (accent && sel && hov) bg = kAmberHover;
    AdArgb bd = sel ? (accent ? kAmber : kAmberBorder) : kBorderSubtle;
    AdArgb fg = sel ? (accent ? kWhite : kAmber) : kInkPrimary;
    c.fillRRBorder(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), radius * s, 1.0f, bg, bd);
    c.drawText(lbl, rc, fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    addHit(rc, id);
  };
  auto drawSwitch = [&](int x, int y, bool on, int id) {
    const int sw = static_cast<int>(std::lround(34.0f * s));
    const int sh = static_cast<int>(std::lround(18.0f * s));
    RECT rc{x, y, x + sw, y + sh};
    const bool hov = (hoveredId_ == id);
    AdArgb bg = on ? (hov ? kAmberHover : kAmber) : (hov ? kSwitchOffHover : kSwitchOff);
    c.fillRR(static_cast<float>(x), static_cast<float>(y), static_cast<float>(sw), static_cast<float>(sh), sh * 0.5f, bg);
    const float kx = on ? (x + sw - sh * 0.5f) : (x + sh * 0.5f);
    c.fillCircle(kx, y + sh * 0.5f, sh * 0.36f, kWhite);
    addHit(rc, id);
  };

  int curY = cardY_ + static_cast<int>(std::lround(8.0f * s));

  // Header with Lucide-style ShieldCheck icon (matches Break Together header)
  c.drawShieldCheck(xL + 9.0f * s, curY + 13.0f * s, 8.0f * s, 1.5f * s, kAmberIcon);
  c.drawText(L"Anti-Distraction", RECT{xL + static_cast<int>(24 * s), curY, xR - static_cast<int>(30 * s), curY + static_cast<int>(26 * s)}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  {
    const int bs = static_cast<int>(std::lround(26.0f * s));
    RECT xrc{xR - bs, curY, xR, curY + bs};
    if (hoveredId_ == kIdClose) {
      c.fillRR(static_cast<float>(xrc.left), static_cast<float>(xrc.top), static_cast<float>(bs), static_cast<float>(bs), 6.0f * s, kHoverStrongBg);
    }
    c.drawText(L"\u00D7", xrc, static_cast<int>(std::lround(17.0f * s)), FW_NORMAL, hoveredId_ == kIdClose ? kInkPrimary : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    addHit(xrc, kIdClose);
  }
  curY = cardY_ + static_cast<int>(std::lround(50.0f * s));

  // Companion Browser Extension status & one-time pairing bar
  {
    const bool hasCode = !snap_.pairingCode.empty();
    const int barH = static_cast<int>(std::lround(hasCode ? 40.0f * s : 28.0f * s));
    c.fillRRBorder(
        static_cast<float>(xL),
        static_cast<float>(curY),
        static_cast<float>(innerW),
        static_cast<float>(barH),
        8.0f * s,
        1.0f,
        hasCode ? kSurfaceSel : kSurfaceCard,
        hasCode ? kAmberBorder : kBorderSubtle);

    if (hasCode) {
      c.drawText(
          L"Extension Pairing Code (90s)",
          RECT{xL + static_cast<int>(10 * s), curY + static_cast<int>(2 * s), xR - static_cast<int>(112 * s), curY + static_cast<int>(17 * s)},
          fTiny, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      c.drawText(
          utf8ToW(snap_.pairingCode),
          RECT{xL + static_cast<int>(10 * s), curY + static_cast<int>(17 * s), xR - static_cast<int>(112 * s), curY + barH - static_cast<int>(2 * s)},
          fBody, FW_BOLD, kAmber, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      drawPill(xR - static_cast<int>(104 * s), curY + static_cast<int>(8 * s), static_cast<int>(50 * s), static_cast<int>(24 * s), copiedFlash_ ? L"Copied" : L"Copy", kIdCopyCode, copiedFlash_, copiedFlash_);
      drawPill(xR - static_cast<int>(50 * s), curY + static_cast<int>(8 * s), static_cast<int>(44 * s), static_cast<int>(24 * s), L"New", kIdPair, false);
    } else if (snap_.extensionConnected) {
      std::wstring st = L"Connected \u00B7 " + (snap_.activeBrowserName.empty() ? L"Browser" : utf8ToW(snap_.activeBrowserName));
      if (!snap_.activeDomain.empty()) st += L" \u00B7 " + utf8ToW(snap_.activeDomain);
      c.fillCircle(xL + 10.0f * s, curY + barH * 0.5f, 3.5f * s, snap_.matchedRuleDomain.empty() ? kSage : kAmber);
      c.drawText(st, RECT{xL + static_cast<int>(20 * s), curY, xR - static_cast<int>(60 * s), curY + barH}, fTiny, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      drawPill(xR - static_cast<int>(56 * s), curY + static_cast<int>(3 * s), static_cast<int>(50 * s), barH - static_cast<int>(6 * s), L"Unpair", kIdUnpair, false);
    } else if (snap_.extensionPaired) {
      c.fillCircle(xL + 10.0f * s, curY + barH * 0.5f, 3.5f * s, kAmber);
      c.drawText(L"Extension paired \u00B7 waiting", RECT{xL + static_cast<int>(20 * s), curY, xR - static_cast<int>(106 * s), curY + barH}, fTiny, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      drawPill(xR - static_cast<int>(102 * s), curY + static_cast<int>(3 * s), static_cast<int>(46 * s), barH - static_cast<int>(6 * s), L"Pair", kIdPair, false);
      drawPill(xR - static_cast<int>(52 * s), curY + static_cast<int>(3 * s), static_cast<int>(46 * s), barH - static_cast<int>(6 * s), L"Unpair", kIdUnpair, false);
    } else {
      c.fillCircle(xL + 10.0f * s, curY + barH * 0.5f, 3.5f * s, kInkDim);
      c.drawText(L"Browser extension not paired", RECT{xL + static_cast<int>(20 * s), curY, xR - static_cast<int>(102 * s), curY + barH}, fTiny, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      drawPill(xR - static_cast<int>(98 * s), curY + static_cast<int>(3 * s), static_cast<int>(92 * s), barH - static_cast<int>(6 * s), L"Pair Extension", kIdPair, true, true);
    }
    curY += barH + static_cast<int>(std::lround(8.0f * s));
  }

  // Toggle rows (exact same height, gap & switch alignment as Break Together)
  const int toggleRowH = static_cast<int>(std::lround(28.0f * s));
  const int swH = static_cast<int>(std::lround(18.0f * s));
  const int swX = xR - static_cast<int>(std::lround(36.0f * s));
  {
    c.drawText(L"Enable Anti-Distraction", RECT{xL, curY, xR - static_cast<int>(46 * s), curY + toggleRowH}, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawSwitch(swX, curY + (toggleRowH - swH) / 2, snap_.settings.enabled, kIdToggleEnabled);
    curY += toggleRowH + static_cast<int>(std::lround(2.0f * s));
  }

  // Auto Close Tabs toggle row (matches Enable Anti-Distraction size & weight)
  {
    c.drawText(L"Auto Close Tabs", RECT{xL, curY, xR - static_cast<int>(46 * s), curY + toggleRowH}, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawSwitch(swX, curY + (toggleRowH - swH) / 2, snap_.settings.autoCloseEnabled, kIdToggleAutoClose);
    curY += toggleRowH + static_cast<int>(std::lround(4.0f * s));
  }

  // Shared right-aligned stepper column so Bubble countdown and Reminders time setters align vertically
  const int stBtnW = static_cast<int>(std::lround(26.0f * s));
  const int stValW = static_cast<int>(std::lround(38.0f * s));
  const int stGap = static_cast<int>(std::lround(3.0f * s));
  const int stTotalW = stBtnW * 2 + stValW + stGap * 2;
  const int stX = xR - stTotalW;
  const int ctrlRowH = static_cast<int>(std::lround(26.0f * s));

  // Bubble countdown row (clean - [10s] + stepper in multiples of 5s)
  {
    const int cd = clampCountdownStep5(snap_.settings.autoCloseCountdownSec);
    c.drawText(L"Bubble Countdown", RECT{xL, curY, stX - static_cast<int>(6 * s), curY + ctrlRowH}, fBody, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    int px = stX;
    drawPill(px, curY, stBtnW, ctrlRowH, L"\u2212", kIdCdMinus, false);
    px += stBtnW + stGap;
    wchar_t cdBuf[16] = {};
    _snwprintf_s(cdBuf, std::size(cdBuf), static_cast<size_t>(-1), L"%ds", cd);
    c.drawText(cdBuf, RECT{px, curY, px + stValW, curY + ctrlRowH}, fBody, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    px += stValW + stGap;
    drawPill(px, curY, stBtnW, ctrlRowH, L"+", kIdCdPlus, false);
    curY += ctrlRowH + static_cast<int>(std::lround(5.0f * s));
  }

  // Reminder frequency row (time setter aligned directly under Bubble Countdown's stepper)
  {
    const bool isOnce = (snap_.settings.frequency == InterventionFrequency::OncePerDay);
    const int repW = static_cast<int>(std::lround(50.0f * s));
    const int onceW = static_cast<int>(std::lround(64.0f * s));
    const int repX = stX - static_cast<int>(6 * s) - repW;
    const int onceX = repX - static_cast<int>(4 * s) - onceW;
    c.drawText(L"Reminders", RECT{xL, curY, onceX - static_cast<int>(4 * s), curY + ctrlRowH}, fBody, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawPill(onceX, curY, onceW, ctrlRowH, L"Once/Day", kIdFreqOnce, isOnce);
    drawPill(repX, curY, repW, ctrlRowH, L"Repeat", kIdFreqRepeat, !isOnce);
    if (!isOnce) {
      int px = stX;
      drawPill(px, curY, stBtnW, ctrlRowH, L"\u2212", kIdCoolMinus, false);
      px += stBtnW + stGap;
      wchar_t cb[16] = {};
      _snwprintf_s(cb, std::size(cb), static_cast<size_t>(-1), L"%dm", snap_.settings.cooldownMinutes);
      c.drawText(cb, RECT{px, curY, px + stValW, curY + ctrlRowH}, fBody, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      px += stValW + stGap;
      drawPill(px, curY, stBtnW, ctrlRowH, L"+", kIdCoolPlus, false);
    }
    curY += ctrlRowH + static_cast<int>(std::lround(10.0f * s));
  }

  c.fillRect(xL, curY, xR, curY + 1, kDivider);
  curY += static_cast<int>(std::lround(8.0f * s));

  // Add site section (matches Enable Anti-Distraction font size & weight)
  c.drawText(L"Add Website Domain", RECT{xL, curY, xR, curY + static_cast<int>(19 * s)}, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  curY += static_cast<int>(std::lround(22.0f * s));
  {
    const int ih = static_cast<int>(std::lround(28.0f * s));
    const int addW = static_cast<int>(std::lround(56.0f * s));
    const int boxW = innerW - addW - static_cast<int>(6 * s);
    RECT boxRc{xL, curY, xL + boxW, curY + ih};
    const bool foc = (focusedField_ == 0);
    c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(boxW), static_cast<float>(ih), 6.0f * s, 1.0f, kSurfaceInput, foc ? kAmberBorder : kBorderRim);
    const int textPadL = xL + static_cast<int>(std::lround(9.0f * s));
    const int textPadR = xL + boxW - static_cast<int>(std::lround(8.0f * s));
    if (inputText_.empty()) {
      // Steady non-blinking placeholder; caret blinks independently at left edge when focused.
      c.drawText(L"example.com", RECT{textPadL, curY, textPadR, curY + ih}, fBody, FW_NORMAL, kInkDim, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      if (foc && caretOn_) {
        const int cw = std::max(1, static_cast<int>(std::lround(1.5f * s)));
        const int cy0 = curY + static_cast<int>(std::lround(6.0f * s));
        const int cy1 = curY + ih - static_cast<int>(std::lround(6.0f * s));
        c.fillRect(textPadL - static_cast<int>(std::lround(1.5f * s)), cy0, textPadL - static_cast<int>(std::lround(1.5f * s)) + cw, cy1, kAmber);
      }
    } else {
      c.drawText(inputText_, RECT{textPadL, curY, textPadR, curY + ih}, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      if (foc && caretOn_) {
        const int tw = measureTextW(inputText_, fBody, FW_NORMAL);
        const int cx = std::min(textPadR - 2, textPadL + tw + 1);
        const int cw = std::max(1, static_cast<int>(std::lround(1.5f * s)));
        const int cy0 = curY + static_cast<int>(std::lround(6.0f * s));
        const int cy1 = curY + ih - static_cast<int>(std::lround(6.0f * s));
        c.fillRect(cx, cy0, cx + cw, cy1, kAmber);
      }
    }
    addHit(boxRc, kIdInputDomain);
    drawPill(xL + boxW + static_cast<int>(6 * s), curY, addW, ih, L"Add", kIdAddSite, true, true);
    curY += ih + static_cast<int>(std::lround(6.0f * s));
  }

  // Manual daily limit inputs: Daily limit: [ 0 ] hr  [ 30 ] min
  {
    const int lh = static_cast<int>(std::lround(26.0f * s));
    c.drawText(L"Daily Limit:", RECT{xL, curY, xL + static_cast<int>(66 * s), curY + lh}, fSmall, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    int px = xL + static_cast<int>(68 * s);
    const int numW = static_cast<int>(std::lround(40.0f * s));

    auto drawNumBox = [&](int bx, const std::wstring& val, bool foc, int id) {
      RECT rc{bx, curY, bx + numW, curY + lh};
      c.fillRRBorder(static_cast<float>(bx), static_cast<float>(curY), static_cast<float>(numW), static_cast<float>(lh), 6.0f * s, 1.0f, kSurfaceInput, foc ? kAmberBorder : kBorderRim);
      const std::wstring shown = val.empty() ? L"0" : val;
      c.drawText(shown, rc, fBody, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      if (foc && caretOn_) {
        const int tw = measureTextW(shown, fBody, FW_SEMIBOLD);
        const int cx = std::min(bx + numW - 4, bx + (numW + tw) / 2 + 2);
        const int cw = std::max(1, static_cast<int>(std::lround(1.5f * s)));
        const int cy0 = curY + static_cast<int>(std::lround(6.0f * s));
        const int cy1 = curY + lh - static_cast<int>(std::lround(6.0f * s));
        c.fillRect(cx, cy0, cx + cw, cy1, kAmber);
      }
      addHit(rc, id);
    };

    // Hours input
    drawNumBox(px, limitHoursText_, focusedField_ == 1, kIdInputHours);
    px += numW + static_cast<int>(4 * s);
    c.drawText(L"hr", RECT{px, curY, px + static_cast<int>(16 * s), curY + lh}, fSmall, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    px += static_cast<int>(20 * s);

    // Minutes input
    drawNumBox(px, limitMinsText_, focusedField_ == 2, kIdInputMins);
    px += numW + static_cast<int>(4 * s);
    c.drawText(L"min", RECT{px, curY, px + static_cast<int>(24 * s), curY + lh}, fSmall, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    px += static_cast<int>(28 * s);
    c.drawText(L"(0h 0m = instant)", RECT{px, curY, xR, curY + lh}, fTiny, FW_NORMAL, kInkDim, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    curY += lh + static_cast<int>(std::lround(errorText_.empty() ? 8.0f * s : 2.0f * s));
  }
  if (!errorText_.empty()) {
    c.drawText(errorText_, RECT{xL, curY, xR, curY + static_cast<int>(14 * s)}, fTiny, FW_NORMAL, kCoral, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    curY += static_cast<int>(std::lround(14.0f * s));
  }

  // Tracked sites list header (matches Enable Anti-Distraction font size & weight)
  {
    const int hh = static_cast<int>(std::lround(24.0f * s));
    const int resetW = static_cast<int>(std::lround(56.0f * s));
    wchar_t hdr[64] = {};
    _snwprintf_s(hdr, std::size(hdr), static_cast<size_t>(-1), L"Tracked Sites (%zu)", snap_.rules.size());
    c.drawText(hdr, RECT{xL, curY, xR - resetW - static_cast<int>(6 * s), curY + hh}, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (!snap_.rules.empty()) {
      drawPill(xR - resetW, curY, resetW, hh, L"Reset", kIdResetToday, false);
    }
    curY += hh + static_cast<int>(std::lround(6.0f * s));
  }

  // Footer geometry (matches Break Together full-width divider & button height)
  const int footY = cardY_ + cardH_ - static_cast<int>(std::lround(46.0f * s));

  // Tracked sites rows (max 3 visible, wheel-scrollable)
  const int rowH = static_cast<int>(std::lround(42.0f * s));
  const int rowGap = static_cast<int>(std::lround(6.0f * s));
  const int maxVisible = 3;
  const int totalRules = static_cast<int>(snap_.rules.size());
  scrollIdx_ = std::clamp(scrollIdx_, 0, std::max(0, totalRules - maxVisible));
  const int listBottomLimit = footY - static_cast<int>(std::lround(8.0f * s));

  if (snap_.rules.empty()) {
    const int eh = std::max(rowH, listBottomLimit - curY);
    const int boxH = std::min(eh, static_cast<int>(92 * s));
    c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(innerW), static_cast<float>(boxH), 8.0f * s, 1.0f, kSurfaceCard, kBorderSubtle);
    const int lineH = static_cast<int>(std::lround(17.0f * s));
    const int lineGap = static_cast<int>(std::lround(2.0f * s));
    const int midY = curY + boxH / 2;
    c.drawText(L"No sites added yet.", RECT{xL + 10, midY - lineH - lineGap / 2, xR - 10, midY - lineGap / 2}, fSmall, FW_NORMAL, kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    c.drawText(L"Type example.com above, set hr/min, and click Add.", RECT{xL + 10, midY + lineGap / 2, xR - 10, midY + lineH + lineGap / 2}, fSmall, FW_NORMAL, kInkDim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  } else {
    for (int vis = 0; vis < maxVisible && (scrollIdx_ + vis) < totalRules; ++vis) {
      const int idx = scrollIdx_ + vis;
      const auto& rule = snap_.rules[static_cast<size_t>(idx)];
      const auto uIt = snap_.usageByDomain.find(rule.domain);
      const int64_t elapsedMs = (uIt != snap_.usageByDomain.end()) ? uIt->second.elapsedMs : 0;
      const int64_t limitMs = static_cast<int64_t>(rule.dailyLimitSeconds) * 1000;
      const bool exceeded = rule.enabled && elapsedMs >= limitMs;
      const float frac = limitMs > 0 ? clampfA(static_cast<float>(elapsedMs) / static_cast<float>(limitMs), 0.0f, 1.0f) : (exceeded ? 1.0f : 0.0f);

      const AdArgb bd = exceeded ? kCoralBorder : kBorderSubtle;
      c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(innerW), static_cast<float>(rowH), 8.0f * s, 1.0f, kSurfaceCard, bd);

      // Enable dot toggle
      const int dotR = static_cast<int>(std::lround(12.0f * s));
      RECT tglRc{xL + static_cast<int>(4 * s), curY + (rowH - dotR * 2) / 2, xL + static_cast<int>(4 * s) + dotR * 2, curY + (rowH + dotR * 2) / 2};
      c.fillCircle(static_cast<float>(tglRc.left + tglRc.right) * 0.5f, static_cast<float>(tglRc.top + tglRc.bottom) * 0.5f, 4.8f * s, !rule.enabled ? kInkDim : (exceeded ? kCoralDot : kSage));
      addHit(tglRc, kIdRuleToggle, idx);

      // Domain & usage text (cleanly separated above progress bar)
      const int tx = xL + static_cast<int>(30 * s);
      const int btnAreaW = static_cast<int>(76 * s);
      c.drawText(utf8ToW(rule.domain), RECT{tx, curY + static_cast<int>(3 * s), xR - btnAreaW, curY + static_cast<int>(21 * s)}, fBody, FW_NORMAL, rule.enabled ? kInkPrimary : kInkDim, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      const std::wstring usageTxt = utf8ToW(formatDurationClock(elapsedMs) + " / " + formatAllowanceLabel(rule.dailyLimitSeconds));
      c.drawText(usageTxt, RECT{tx, curY + static_cast<int>(21 * s), xR - btnAreaW, curY + static_cast<int>(34 * s)}, fTiny, FW_NORMAL, exceeded ? kCoral : kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

      // Thin progress bar
      const float bx = static_cast<float>(tx);
      const float bw = static_cast<float>((xR - btnAreaW) - tx - static_cast<int>(6 * s));
      const float by = static_cast<float>(curY + rowH - static_cast<int>(6 * s));
      if (bw > 10.0f) {
        c.fillRR(bx, by, bw, 3.0f * s, 1.5f * s, kTrackBg);
        if (frac > 0.01f) {
          c.fillRR(bx, by, std::max(3.0f * s, bw * frac), 3.0f * s, 1.5f * s, exceeded ? kCoralDot : kAmber);
        }
      }

      // [+5m] button
      const int bh = static_cast<int>(std::lround(24.0f * s));
      const int byBtn = curY + (rowH - bh) / 2;
      RECT bRc{xR - static_cast<int>(70 * s), byBtn, xR - static_cast<int>(30 * s), byBtn + bh};
      const bool bHov = (hoveredId_ == kIdRuleBonus && hoveredRule_ == idx);
      c.fillRRBorder(static_cast<float>(bRc.left), static_cast<float>(bRc.top), static_cast<float>(bRc.right - bRc.left), static_cast<float>(bh), 6.0f * s, 1.0f, bHov ? kSurfaceSel : kWhite, kBorderRim);
      c.drawText(L"+5m", bRc, fTiny, FW_SEMIBOLD, kAmber, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addHit(bRc, kIdRuleBonus, idx);

      // [x] remove button
      RECT rRc{xR - static_cast<int>(26 * s), byBtn, xR - static_cast<int>(6 * s), byBtn + bh};
      const bool rHov = (hoveredId_ == kIdRuleRemove && hoveredRule_ == idx);
      if (rHov) c.fillRR(static_cast<float>(rRc.left), static_cast<float>(rRc.top), static_cast<float>(rRc.right - rRc.left), static_cast<float>(bh), 6.0f * s, kCoralBg);
      c.drawText(L"\u00D7", rRc, static_cast<int>(std::lround(14.0f * s)), FW_NORMAL, rHov ? kCoral : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addHit(rRc, kIdRuleRemove, idx);

      curY += rowH + rowGap;
    }
  }

  // Footer: full-width divider + Done (matches Break Together)
  c.fillRect(cardX_ + 2, footY, cardX_ + cardW_ - 2, footY + 1, kDivider);
  const int btnY = cardY_ + cardH_ - static_cast<int>(std::lround(38.0f * s));
  const int btnH = static_cast<int>(std::lround(28.0f * s));
  drawPill(xR - static_cast<int>(std::lround(76.0f * s)), btnY, static_cast<int>(std::lround(76.0f * s)), btnH, L"Done", kIdDone, true, true, 7.0f);

  c.present(hwnd_, posX_, posY_);
}

int AntiDistractionPanelWindow::hitTest(int x, int y, int& outRuleIdx) const {
  POINT pt{x, y};
  for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i) {
    if (PtInRect(&hits_[static_cast<size_t>(i)].rc, pt)) {
      outRuleIdx = hits_[static_cast<size_t>(i)].ruleIndex;
      return hits_[static_cast<size_t>(i)].id;
    }
  }
  outRuleIdx = -1;
  return -1;
}

void AntiDistractionPanelWindow::onActivate(int id, int ruleIdx) {
  AntiDistractionSettings cfg = snap_.settings;
  switch (id) {
    case kIdClose:
    case kIdDone:
      close();
      return;
    case kIdPair:
      copiedFlash_ = false;
      if (cb_.onStartPairing) cb_.onStartPairing();
      return;
    case kIdCopyCode:
      copyPairingCodeToClipboard();
      return;
    case kIdUnpair:
      copiedFlash_ = false;
      if (cb_.onDisconnectExtension) cb_.onDisconnectExtension();
      return;
    case kIdToggleEnabled:
      cfg.enabled = !cfg.enabled;
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdToggleAutoClose:
      cfg.autoCloseEnabled = !cfg.autoCloseEnabled;
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdCdMinus:
      cfg.autoCloseCountdownSec = clampCountdownStep5(cfg.autoCloseCountdownSec - 5);
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdCdPlus:
      cfg.autoCloseCountdownSec = clampCountdownStep5(cfg.autoCloseCountdownSec + 5);
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdFreqOnce:
      cfg.frequency = InterventionFrequency::OncePerDay;
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdFreqRepeat:
      cfg.frequency = InterventionFrequency::Periodic;
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdCoolMinus:
      cfg.cooldownMinutes = std::clamp(cfg.cooldownMinutes - 1, 1, 60);
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdCoolPlus:
      cfg.cooldownMinutes = std::clamp(cfg.cooldownMinutes + 1, 1, 60);
      if (cb_.onUpdateSettings) cb_.onUpdateSettings(cfg);
      return;
    case kIdInputDomain:
      focusedField_ = 0;
      caretOn_ = true;
      render();
      return;
    case kIdInputHours:
      focusedField_ = 1;
      caretOn_ = true;
      render();
      return;
    case kIdInputMins:
      focusedField_ = 2;
      caretOn_ = true;
      render();
      return;
    case kIdAddSite:
      submitNewSite();
      return;
    case kIdRuleToggle:
      if (ruleIdx >= 0 && ruleIdx < static_cast<int>(snap_.rules.size()) && cb_.onToggleSite) {
        cb_.onToggleSite(snap_.rules[static_cast<size_t>(ruleIdx)].domain);
      }
      return;
    case kIdRuleBonus:
      if (ruleIdx >= 0 && ruleIdx < static_cast<int>(snap_.rules.size()) && cb_.onAddBonus) {
        cb_.onAddBonus(snap_.rules[static_cast<size_t>(ruleIdx)].domain, 300);
      }
      return;
    case kIdRuleRemove:
      if (ruleIdx >= 0 && ruleIdx < static_cast<int>(snap_.rules.size()) && cb_.onRemoveSite) {
        cb_.onRemoveSite(snap_.rules[static_cast<size_t>(ruleIdx)].domain);
      }
      return;
    case kIdResetToday:
      if (cb_.onResetToday) cb_.onResetToday();
      return;
    default:
      return;
  }
}

LRESULT CALLBACK AntiDistractionPanelWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<AntiDistractionPanelWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<AntiDistractionPanelWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT AntiDistractionPanelWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam) == WA_INACTIVE && open_) {
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - openedAt_).count();
        if (elapsedMs >= 160) {
          close();
        }
      }
      return 0;

    case WM_TIMER:
      if (wParam == caretTimerId_ && open_) {
        caretOn_ = !caretOn_;
        render();
      }
      return 0;

    case WM_MOUSEWHEEL: {
      const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
      if (snap_.rules.size() > 3) {
        scrollIdx_ = std::clamp(scrollIdx_ + (delta < 0 ? 1 : -1), 0, static_cast<int>(snap_.rules.size()) - 3);
        render();
      }
      return 0;
    }

    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        close();
        return 0;
      }
      if (wParam == VK_TAB) {
        focusedField_ = (focusedField_ + ((GetKeyState(VK_SHIFT) & 0x8000) ? 2 : 1)) % 3;
        caretOn_ = true;
        render();
        return 0;
      }
      if (wParam == VK_RETURN) {
        submitNewSite();
        return 0;
      }
      if (wParam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        pasteFromClipboard();
        return 0;
      }
      if (wParam == VK_BACK && (GetKeyState(VK_CONTROL) & 0x8000)) {
        if (focusedField_ == 0) inputText_.clear();
        else if (focusedField_ == 1) limitHoursText_.clear();
        else limitMinsText_.clear();
        errorText_.clear();
        render();
        return 0;
      }
      break;

    case WM_CHAR: {
      const wchar_t ch = static_cast<wchar_t>(wParam);
      if (ch == L'\t' || ch == L'\r' || ch == L'\n') return 0;
      if (ch == L'\b') {
        std::wstring& target = (focusedField_ == 0) ? inputText_ : (focusedField_ == 1 ? limitHoursText_ : limitMinsText_);
        if (!target.empty()) {
          target.pop_back();
          errorText_.clear();
          caretOn_ = true;
          render();
        }
        return 0;
      }
      if (focusedField_ == 0) {
        if (ch >= 32 && ch != 127 && inputText_.size() < 120) {
          inputText_.push_back(ch);
          errorText_.clear();
          caretOn_ = true;
          render();
        }
      } else {
        if (ch >= L'0' && ch <= L'9') {
          std::wstring& target = (focusedField_ == 1) ? limitHoursText_ : limitMinsText_;
          if (target == L"0") target.clear();
          if (target.size() < 2) {
            target.push_back(ch);
          }
          caretOn_ = true;
          render();
        }
      }
      return 0;
    }

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      int rIdx = -1;
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), rIdx);
      if (hit != hoveredId_ || rIdx != hoveredRule_) {
        hoveredId_ = hit;
        hoveredRule_ = rIdx;
        render();
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredId_ != -1 || hoveredRule_ != -1) {
        hoveredId_ = -1;
        hoveredRule_ = -1;
        render();
      }
      return 0;

    case WM_LBUTTONUP: {
      int rIdx = -1;
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), rIdx);
      if (hit >= 0) {
        onActivate(hit, rIdx);
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace ponpon
