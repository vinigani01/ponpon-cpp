#include "win_reminders_ui.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <iterator>
#include <vector>

#include "win_theme.hpp"

namespace ponpon {
namespace {

constexpr wchar_t kRemindersPanelClass[] = L"PonponRemindersPanelWnd";
constexpr wchar_t kRemindersPopupClass[] = L"PonponRemindersPopupWnd";
constexpr wchar_t kReminderBubbleClass[] = L"PonponReminderBubbleWnd";
constexpr wchar_t kMissedBadgeClass[] = L"PonponMissedReminderBadgeWnd";

struct RmArgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

constexpr RmArgb kSurface = ui::asColor<RmArgb>(ui::kCreamCard);
constexpr RmArgb kBubbleSurface = ui::asColor<RmArgb>(ui::kCreamBubble);
constexpr RmArgb kSurfaceHeader = ui::asColor<RmArgb>(ui::kHeaderTint);
constexpr RmArgb kSurfaceCard = ui::asColor<RmArgb>(ui::kSubCard);
constexpr RmArgb kSurfaceInput = ui::asColor<RmArgb>(ui::kInputBg);
constexpr RmArgb kSurfaceSel = ui::asColor<RmArgb>(ui::kSoftAmber);
constexpr RmArgb kBorderRim = ui::asColor<RmArgb>(ui::kBorder);
constexpr RmArgb kBorderBubble = ui::asColor<RmArgb>(ui::kBorderBubble);
constexpr RmArgb kBorderSubtle = ui::asColor<RmArgb>(ui::kBorderSubtle);
constexpr RmArgb kDivider = ui::asColor<RmArgb>(ui::kDivider);
constexpr RmArgb kHoverStrongBg = ui::asColor<RmArgb>(ui::kHoverStrong);
constexpr RmArgb kSwitchOff = ui::asColor<RmArgb>(ui::kSwitchOff);
constexpr RmArgb kSwitchOffHover = ui::asColor<RmArgb>(ui::kSwitchOffHover);
constexpr RmArgb kAmber = ui::asColor<RmArgb>(ui::kAmber);
constexpr RmArgb kAmberHover = ui::asColor<RmArgb>(ui::kAmberHover);
constexpr RmArgb kAmberBorder = ui::asColor<RmArgb>(ui::kAmberBorder);
constexpr RmArgb kAmberSoftBg = ui::asColor<RmArgb>(ui::kAmberSoftBg);
constexpr RmArgb kAmberIcon = ui::asColor<RmArgb>(ui::kIconClock);
constexpr RmArgb kSage = ui::asColor<RmArgb>(ui::kEmerald);
constexpr RmArgb kSageBg = ui::asColor<RmArgb>(ui::kEmeraldBg);
constexpr RmArgb kSageBorder = ui::asColor<RmArgb>(ui::kEmeraldBorder);
constexpr RmArgb kCoral = ui::asColor<RmArgb>(ui::kRed);
constexpr RmArgb kCoralDot = ui::asColor<RmArgb>(ui::kCoralDot);
constexpr RmArgb kCoralBg = ui::asColor<RmArgb>(ui::kRedBg);
constexpr RmArgb kCoralBorder = ui::asColor<RmArgb>(ui::kRedBorder);
constexpr RmArgb kInkPrimary = ui::asColor<RmArgb>(ui::kInkPrimary);
constexpr RmArgb kInkMuted = ui::asColor<RmArgb>(ui::kInkMuted);
constexpr RmArgb kInkDim = ui::asColor<RmArgb>(ui::kInkDim);
constexpr RmArgb kWhite = ui::asColor<RmArgb>(ui::kWhite);

constexpr int kEarlyOpts[] = {0, 5, 10, 15, 30, 60};
constexpr const wchar_t* kEarlyLabels[] = {L"None", L"5m", L"10m", L"15m", L"30m", L"1h"};

float clampfR(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float sdRoundedBoxR(float px, float py, float cx, float cy, float hw, float hh, float r) {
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

std::wstring singleLinePreview(const std::wstring& ws) {
  std::wstring out;
  out.reserve(ws.size());
  for (wchar_t ch : ws) {
    if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
      if (!out.empty() && out.back() != L' ') out.push_back(L' ');
    } else {
      out.push_back(ch);
    }
  }
  return out;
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

int measureTextWidth(const std::wstring& txt, int pxHeight, int weight) {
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

int measureWrappedHeight(const std::wstring& txt, int widthPx, int pxHeight, int weight) {
  if (txt.empty() || widthPx <= 8) return pxHeight;
  HDC screen = GetDC(nullptr);
  if (!screen) return pxHeight;
  HFONT f = makeFont(pxHeight, weight);
  HGDIOBJ oldF = f ? SelectObject(screen, f) : nullptr;
  RECT rc{0, 0, widthPx, 1000};
  DrawTextW(screen, txt.c_str(), static_cast<int>(txt.size()), &rc, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
  if (oldF) SelectObject(screen, oldF);
  if (f) DeleteObject(f);
  ReleaseDC(nullptr, screen);
  return std::max(pxHeight, static_cast<int>(rc.bottom - rc.top));
}

struct RmDib {
  int w = 0;
  int h = 0;
  HDC memDc = nullptr;
  HBITMAP dib = nullptr;
  HGDIOBJ oldBmp = nullptr;
  uint32_t* px = nullptr;

  RmDib(int width, int height) : w(width), h(height) {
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

  ~RmDib() {
    if (memDc) {
      if (oldBmp) SelectObject(memDc, oldBmp);
      if (dib) DeleteObject(dib);
      DeleteDC(memDc);
    }
  }

  bool valid() const { return px && memDc; }

  void blendPixel(int x, int y, RmArgb c, float aMul) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const float sa = (static_cast<float>(c.a) / 255.0f) * clampfR(aMul, 0.0f, 1.0f);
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
    const uint32_t oa = static_cast<uint32_t>(std::lround(clampfR(sa + da * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t or_ = static_cast<uint32_t>(std::lround(clampfR(sr + dr * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t og = static_cast<uint32_t>(std::lround(clampfR(sg + dg * inv, 0.0f, 1.0f) * 255.0f));
    const uint32_t ob = static_cast<uint32_t>(std::lround(clampfR(sb + db * inv, 0.0f, 1.0f) * 255.0f));
    dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
  }

  void fillRR(float x, float y, float rw, float rh, float rad, RmArgb fill, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxR(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        const float cov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, fill, cov * aMul);
      }
    }
  }

  void fillRRBorder(float x, float y, float rw, float rh, float rad, float bw, RmArgb fill, RmArgb border, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - bw - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - bw - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + bw + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + bw + 2.0f)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxR(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        const float fillCov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (fillCov > 0.002f) blendPixel(pxI, py, fill, fillCov * aMul);
        const float ring = clampfR(0.5f - (std::abs(d + bw * 0.5f) - bw * 0.5f), 0.0f, 1.0f);
        if (ring > 0.002f) blendPixel(pxI, py, border, ring * aMul);
      }
    }
  }

  void drawCard(float x, float y, float rw, float rh, float rad, float shadowSpread, RmArgb fill = kSurface, RmArgb border = kBorderRim, float borderW = 1.2f, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - shadowSpread)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - shadowSpread * 0.7f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + shadowSpread)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + shadowSpread)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxR(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        if (d > 0.0f && d < shadowSpread) {
          const float ds = sdRoundedBoxR(pxI + 0.5f, py - 3.0f + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
          if (ds > 0.0f && ds < shadowSpread) {
            const float u = 1.0f - ds / shadowSpread;
            blendPixel(pxI, py, RmArgb{ui::kShadowR, ui::kShadowG, ui::kShadowB, 72}, u * u * u * aMul);
          }
        }
        const float fillCov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (fillCov > 0.002f) blendPixel(pxI, py, fill, fillCov * aMul);
        const float ring = clampfR(0.5f - (std::abs(d + borderW * 0.5f) - borderW * 0.5f), 0.0f, 1.0f);
        if (ring > 0.002f) blendPixel(pxI, py, border, ring * aMul);
      }
    }
  }

  void drawLine(float x0, float y0, float x1, float y1, float thick, RmArgb col, float aMul = 1.0f) {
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
        const float t = len2 > 1e-6f ? clampfR(((px - x0) * dx + (pyf - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
        const float d = std::hypot(px - (x0 + dx * t), pyf - (y0 + dy * t)) - halfT;
        const float cov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, col, cov * aMul);
      }
    }
  }

  void fillCircle(float cx, float cy, float r, RmArgb col, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 2.0f)));
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = std::hypot(pxI + 0.5f - cx, py + 0.5f - cy) - r;
        const float cov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, col, cov * aMul);
      }
    }
  }

  void drawCircleStroke(float cx, float cy, float r, float thick, RmArgb col, float aMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - halfT - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - halfT - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + halfT + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + halfT + 2.0f)));
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = std::abs(std::hypot(pxI + 0.5f - cx, py + 0.5f - cy) - r) - halfT;
        const float cov = clampfR(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.002f) blendPixel(pxI, py, col, cov * aMul);
      }
    }
  }

  void fillTriangle(float ax, float ay, float bx, float by, float cx, float cy, RmArgb col, float aMul = 1.0f) {
    const int minX = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}) - 1.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(std::max({ax, bx, cx}) + 1.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min({ay, by, cy}) - 1.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(std::max({ay, by, cy}) + 1.0f)));
    auto edge = [](float px, float py, float x0, float y0, float x1, float y1) {
      return (px - x0) * (y1 - y0) - (py - y0) * (x1 - x0);
    };
    const float area = edge(cx, cy, ax, ay, bx, by);
    if (std::abs(area) < 1e-4f) return;
    const float sign = area > 0.0f ? 1.0f : -1.0f;
    for (int py = minY; py <= maxY; ++py) {
      for (int pxI = minX; pxI <= maxX; ++pxI) {
        const float px = pxI + 0.5f;
        const float pyf = py + 0.5f;
        if (edge(px, pyf, ax, ay, bx, by) * sign >= 0.0f &&
            edge(px, pyf, bx, by, cx, cy) * sign >= 0.0f &&
            edge(px, pyf, cx, cy, ax, ay) * sign >= 0.0f) {
          blendPixel(pxI, py, col, aMul);
        }
      }
    }
  }

  void drawBellIcon(float cx, float cy, float u, float t, RmArgb col, float aMul = 1.0f) {
    fillCircle(cx, cy - u * 0.06f, u * 0.44f, col, 0.14f * aMul);
    // Dome arc approximated cleanly
    const int segs = 12;
    for (int i = 0; i < segs; ++i) {
      const float a0 = 3.1415926f + (static_cast<float>(i) / segs) * 3.1415926f;
      const float a1 = 3.1415926f + (static_cast<float>(i + 1) / segs) * 3.1415926f;
      drawLine(
          cx + std::cos(a0) * u * 0.42f, cy - u * 0.14f + std::sin(a0) * u * 0.42f,
          cx + std::cos(a1) * u * 0.42f, cy - u * 0.14f + std::sin(a1) * u * 0.42f,
          t, col, aMul);
    }
    drawLine(cx - u * 0.42f, cy - u * 0.14f, cx - u * 0.56f, cy + u * 0.34f, t, col, aMul);
    drawLine(cx + u * 0.42f, cy - u * 0.14f, cx + u * 0.56f, cy + u * 0.34f, t, col, aMul);
    drawLine(cx - u * 0.62f, cy + u * 0.34f, cx + u * 0.62f, cy + u * 0.34f, t, col, aMul);
    // Top knob & clapper
    drawLine(cx, cy - u * 0.66f, cx, cy - u * 0.56f, t, col, aMul);
    fillCircle(cx, cy + u * 0.56f, u * 0.13f, col, aMul);
  }

  void drawClockIcon(float cx, float cy, float u, float t, RmArgb col, float aMul = 1.0f) {
    fillCircle(cx, cy, u * 0.60f, col, 0.12f * aMul);
    drawCircleStroke(cx, cy, u * 0.60f, t, col, aMul);
    drawLine(cx, cy, cx, cy - u * 0.34f, t, col, aMul);
    drawLine(cx, cy, cx + u * 0.25f, cy + u * 0.14f, t, col, aMul);
  }

  void drawPencilIcon(float cx, float cy, float u, float t, RmArgb col) {
    // Outlined diagonal pencil matching Lucide Pencil proportions
    const float tipX = cx - u * 0.48f, tipY = cy + u * 0.48f;
    const float blX = cx - u * 0.36f, blY = cy + u * 0.14f;
    const float brX = cx - u * 0.14f, brY = cy + u * 0.36f;
    const float tlX = cx + u * 0.22f, tlY = cy - u * 0.44f;
    const float trX = cx + u * 0.44f, trY = cy - u * 0.22f;
    const float clX = cx + u * 0.08f, clY = cy - u * 0.30f;
    const float crX = cx + u * 0.30f, crY = cy - u * 0.08f;
    drawLine(blX, blY, tlX, tlY, t, col);
    drawLine(brX, brY, trX, trY, t, col);
    drawLine(tlX, tlY, trX, trY, t, col);
    drawLine(clX, clY, crX, crY, t * 0.9f, col);
    drawLine(blX, blY, tipX, tipY, t, col);
    drawLine(brX, brY, tipX, tipY, t, col);
  }

  void drawTrashIcon(float cx, float cy, float u, float t, RmArgb col) {
    // Outlined bin with handle and inner slats matching Lucide Trash2
    drawLine(cx - u * 0.50f, cy - u * 0.32f, cx + u * 0.50f, cy - u * 0.32f, t, col);
    drawLine(cx - u * 0.18f, cy - u * 0.50f, cx + u * 0.18f, cy - u * 0.50f, t, col);
    drawLine(cx - u * 0.18f, cy - u * 0.50f, cx - u * 0.18f, cy - u * 0.32f, t * 0.9f, col);
    drawLine(cx + u * 0.18f, cy - u * 0.50f, cx + u * 0.18f, cy - u * 0.32f, t * 0.9f, col);
    drawLine(cx - u * 0.36f, cy - u * 0.30f, cx - u * 0.30f, cy + u * 0.48f, t, col);
    drawLine(cx + u * 0.36f, cy - u * 0.30f, cx + u * 0.30f, cy + u * 0.48f, t, col);
    drawLine(cx - u * 0.30f, cy + u * 0.48f, cx + u * 0.30f, cy + u * 0.48f, t, col);
    drawLine(cx - u * 0.12f, cy - u * 0.10f, cx - u * 0.11f, cy + u * 0.28f, t * 0.85f, col);
    drawLine(cx + u * 0.12f, cy - u * 0.10f, cx + u * 0.11f, cy + u * 0.28f, t * 0.85f, col);
  }

  void fillRect(int x0, int y0, int x1, int y1, RmArgb col, float aMul = 1.0f) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(w, x1);
    y1 = std::min(h, y1);
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        blendPixel(x, y, col, aMul);
      }
    }
  }

  void drawText(const std::wstring& txt, RECT rc, int pxH, int weight, RmArgb col, UINT flags, float aMul = 1.0f) {
    const int tw = rc.right - rc.left;
    const int th = rc.bottom - rc.top;
    if (tw <= 0 || th <= 0 || txt.empty() || aMul <= 0.01f) return;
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
          blendPixel(rc.left + x, rc.top + y, col, (lum / 255.0f) * aMul);
        }
      }
    }
    DeleteObject(bmp);
    DeleteDC(tdc);
  }

  void drawRectStroke(float x, float y, float rw, float rh, float rad, float bw, RmArgb border, float aMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(x - bw - 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - bw - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + bw + 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + bw + 2.0f)));
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBoxR(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, rad);
        const float ring = clampfR(0.5f - (std::abs(d + bw * 0.5f) - bw * 0.5f), 0.0f, 1.0f);
        if (ring > 0.002f) blendPixel(pxI, py, border, ring * aMul);
      }
    }
  }

  void drawCalendarIcon(float cx, float cy, float u, float t, RmArgb col) {
    drawRectStroke(cx - u * 0.62f, cy - u * 0.44f, u * 1.24f, u * 1.08f, u * 0.16f, t, col);
    drawLine(cx - u * 0.60f, cy - u * 0.10f, cx + u * 0.60f, cy - u * 0.10f, t * 0.9f, col);
    drawLine(cx - u * 0.28f, cy - u * 0.64f, cx - u * 0.28f, cy - u * 0.30f, t, col);
    drawLine(cx + u * 0.28f, cy - u * 0.64f, cx + u * 0.28f, cy - u * 0.30f, t, col);
  }

  void drawChevronDown(float cx, float cy, float u, float t, RmArgb col) {
    drawLine(cx - u * 0.42f, cy - u * 0.18f, cx, cy + u * 0.24f, t, col);
    drawLine(cx, cy + u * 0.24f, cx + u * 0.42f, cy - u * 0.18f, t, col);
  }

  void present(HWND hwnd, int x, int y) {
    if (!hwnd || !valid()) return;
    POINT dst{x, y};
    SIZE sz{w, h};
    POINT src{0, 0};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, nullptr, &dst, &sz, memDc, &src, 0, &bf, ULW_ALPHA);
  }
};

// Pure local calendar helpers for built-in date/time pickers
bool toLocalTmR(int64_t epochMs, std::tm& outTm) {
  const time_t sec = static_cast<time_t>(epochMs / 1000);
#ifdef _WIN32
  return localtime_s(&outTm, &sec) == 0;
#else
  return localtime_r(&sec, &outTm) != nullptr;
#endif
}

bool isLeapYearR(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonthR(int year, int month) {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 30;
  if (month == 2 && isLeapYearR(year)) return 29;
  return kDays[month - 1];
}

int firstDayOfWeekR(int year, int month) {
  std::tm t{};
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = 1;
  t.tm_hour = 12;
  t.tm_isdst = -1;
  std::mktime(&t);
  return t.tm_wday; // 0=Sun..6=Sat
}

int weekRowCountR(int year, int month) {
  const int dow = firstDayOfWeekR(year, month);
  const int dim = daysInMonthR(year, month);
  return (dow + dim + 6) / 7;
}

int compareYmdR(int y1, int m1, int d1, int y2, int m2, int d2) {
  if (y1 != y2) return (y1 < y2) ? -1 : 1;
  if (m1 != m2) return (m1 < m2) ? -1 : 1;
  if (d1 != d2) return (d1 < d2) ? -1 : 1;
  return 0;
}

void addDaysYmdR(int& y, int& m, int& d, int deltaDays) {
  std::tm t{};
  t.tm_year = y - 1900;
  t.tm_mon = m - 1;
  t.tm_mday = d + deltaDays;
  t.tm_hour = 12;
  t.tm_isdst = -1;
  std::mktime(&t);
  y = t.tm_year + 1900;
  m = t.tm_mon + 1;
  d = t.tm_mday;
}

void getTodayYmdR(int& outY, int& outM, int& outD) {
  std::tm t{};
  if (toLocalTmR(currentEpochMs(), t)) {
    outY = t.tm_year + 1900;
    outM = t.tm_mon + 1;
    outD = t.tm_mday;
  } else {
    outY = 2026;
    outM = 12;
    outD = 20;
  }
}

std::wstring formatFriendlyDateW(int y, int m, int d) {
  static constexpr const wchar_t* kMonShort[12] = {
      L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
      L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
  int ty = 0, tm_ = 0, td = 0;
  getTodayYmdR(ty, tm_, td);
  const wchar_t* mon = (m >= 1 && m <= 12) ? kMonShort[m - 1] : L"Jan";
  wchar_t buf[64] = {};
  if (y == ty && m == tm_ && d == td) {
    _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"Today \u00B7 %ls %d", mon, d);
    return buf;
  }
  int ny = ty, nm = tm_, nd = td;
  addDaysYmdR(ny, nm, nd, 1);
  if (y == ny && m == nm && d == nd) {
    _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"Tomorrow \u00B7 %ls %d", mon, d);
    return buf;
  }
  if (y == ty) {
    _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%ls %d", mon, d);
  } else {
    _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%ls %d, %d", mon, d, y);
  }
  return buf;
}

std::wstring formatFriendlyTimeW(int hour24, int minute) {
  const wchar_t* ap = (hour24 >= 12) ? L"PM" : L"AM";
  int h12 = hour24 % 12;
  if (h12 == 0) h12 = 12;
  wchar_t buf[32] = {};
  _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%d:%02d %ls", h12, minute, ap);
  return buf;
}

std::wstring formatMonthYearW(int year, int month) {
  static constexpr const wchar_t* kMonFull[12] = {
      L"January", L"February", L"March", L"April", L"May", L"June",
      L"July", L"August", L"September", L"October", L"November", L"December"};
  const wchar_t* mon = (month >= 1 && month <= 12) ? kMonFull[month - 1] : L"January";
  wchar_t buf[48] = {};
  _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%ls %d", mon, year);
  return buf;
}

bool parseYmdString(const std::string& s, int& outY, int& outM, int& outD) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  int y = 0, m = 0, d = 0;
  if (std::sscanf(s.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3) return false;
  if (y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1 || d > daysInMonthR(y, m)) return false;
  outY = y;
  outM = m;
  outD = d;
  return true;
}

bool parseHmString(const std::string& s, int& outH, int& outM) {
  if (s.size() != 5 || s[2] != ':') return false;
  int h = 0, m = 0;
  if (std::sscanf(s.c_str(), "%2d:%2d", &h, &m) != 2) return false;
  if (h < 0 || h > 23 || m < 0 || m > 59) return false;
  outH = h;
  outM = m;
  return true;
}

enum RmCtrlId : int {
  kIdClose = 1,
  kIdNewToggle = 2,
  kIdToggleDesktop = 3,
  kIdInputTitle = 4,
  kIdDateTrigger = 5,
  kIdTimeTrigger = 6,
  kIdEarlyBase = 10, // 10..15
  kIdCancelForm = 20,
  kIdSaveForm = 21,
  kIdDismissAllMissed = 22,
  kIdDone = 23,
  kIdEditItem = 40,
  kIdDeleteItem = 41,
  // Floating Date popup controls
  kIdPopCalPrev = 60,
  kIdPopCalNext = 61,
  kIdPopCalToday = 62,
  kIdPopCalDayBase = 100, // 101..131
  // Floating Time popup controls
  kIdPopHourBase = 200, // 201..212 (12h hour 1..12)
  kIdPopMinBase = 300,  // 300..359 (minute 0..59)
  kIdPopAm = 400,
  kIdPopPm = 401,
};

} // namespace

// ============================================================================
// RemindersPanelWindow
// ============================================================================

RemindersPanelWindow::~RemindersPanelWindow() {
  destroy();
}

bool RemindersPanelWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    RemindersPanelCallbacks callbacks) {
  if (hwnd_) return true;
  cb_ = std::move(callbacks);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = RemindersPanelWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kRemindersPanelClass;
  RegisterClassExW(&wc);

  WNDCLASSEXW pwc{};
  pwc.cbSize = sizeof(pwc);
  pwc.lpfnWndProc = RemindersPanelWindow::popupWndProc;
  pwc.hInstance = hInstance;
  pwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  pwc.lpszClassName = kRemindersPopupClass;
  RegisterClassExW(&pwc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kRemindersPanelClass,
      L"Ponpon Reminders",
      WS_POPUP,
      0, 0, winW_, winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  if (!hwnd_) return false;

  popupHwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kRemindersPopupClass,
      L"Ponpon Reminder Picker",
      WS_POPUP,
      0, 0, popW_, popH_,
      hwnd_,
      nullptr,
      hInstance,
      this);
  return true;
}

void RemindersPanelWindow::destroy() {
  closePopup();
  if (popupHwnd_) {
    DestroyWindow(popupHwnd_);
    popupHwnd_ = nullptr;
  }
  if (hwnd_) {
    KillTimer(hwnd_, caretTimerId_);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
}

int RemindersPanelWindow::currentListMaxVisible() const {
  return 4;
}

int RemindersPanelWindow::currentCardHeightLogical() const {
  if (!formOpen_) {
    // Tightly fit header (42) + action bar (46) + list header (37) + content + gap (10) + footer (49)
    const int n = static_cast<int>(snap_.reminders.size());
    const int listH = (n == 0) ? 74 : (std::min(n, currentListMaxVisible()) * 46 + (std::min(n, currentListMaxVisible()) - 1) * 6);
    return 125 + listH + 10 + 49;
  }
  // Form mode hides scheduled list and NEVER grows when Date/Time popups open.
  int h = 182; // header + message + Date/Time labels & triggers
  h += 10 + 26; // Heads-up row
  if (!errorText_.empty()) h += 6 + 16;
  h += 10 + 49; // footer divider + buttons + bottom pad
  return h;
}

void RemindersPanelWindow::computeLayout() {
  const float s = dpiScale_;
  const int pad = static_cast<int>(std::lround(14.0f * s));
  const int prevX = posX_;
  const int prevY = posY_;
  const int prevW = winW_;
  const int prevH = winH_;

  cardW_ = static_cast<int>(std::lround(ui::kPanelWidth * s));
  cardH_ = static_cast<int>(std::lround(static_cast<float>(currentCardHeightLogical()) * s));
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2;
  cardX_ = pad;
  cardY_ = pad;

  const ui::PanelPos pos = ui::computeAbovePonponRect(anchor_, cardX_, cardY_, cardW_, cardH_);
  posX_ = pos.x;
  posY_ = pos.y;

  if (open_ && hwnd_ && (posX_ != prevX || posY_ != prevY || winW_ != prevW || winH_ != prevH)) {
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE);
  }
}

void RemindersPanelWindow::openNear(
    const ui::PanelAnchor& anchor,
    const ReminderSnapshot& snap) {
  if (!hwnd_) return;
  closePopup();
  anchor_ = anchor;
  dpiScale_ = std::max(1.0f, anchor.dpiScale);
  workArea_ = RECT{anchor.workLeft, anchor.workTop, anchor.workRight, anchor.workBottom};
  snap_ = snap;
  hoveredId_ = -1;
  hoveredIdx_ = -1;
  errorText_.clear();
  caretOn_ = true;
  if (!formOpen_) {
    editingId_.clear();
  }
  computeLayout();
  open_ = true;
  openedAt_ = std::chrono::steady_clock::now();
  render();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  SetTimer(hwnd_, caretTimerId_, 530, nullptr);
}

void RemindersPanelWindow::updateSnapshot(const ReminderSnapshot& snap) {
  if (!open_ || !hwnd_) return;
  snap_ = snap;
  computeLayout();
  render();
}

void RemindersPanelWindow::close() {
  if (!open_) return;
  open_ = false;
  closePopup();
  hoveredId_ = -1;
  hoveredIdx_ = -1;
  if (hwnd_) {
    KillTimer(hwnd_, caretTimerId_);
    ShowWindow(hwnd_, SW_HIDE);
  }
  if (cb_.onClosed) cb_.onClosed();
}

void RemindersPanelWindow::syncDateTimeStrings() {
  wchar_t db[32] = {};
  wchar_t tb[32] = {};
  _snwprintf_s(db, std::size(db), static_cast<size_t>(-1), L"%04d-%02d-%02d", selYear_, selMonth_, selDay_);
  _snwprintf_s(tb, std::size(tb), static_cast<size_t>(-1), L"%02d:%02d", selHour24_, selMinute_);
  dateText_ = db;
  timeText_ = tb;
}

void RemindersPanelWindow::setSelectedYmd(int y, int m, int d) {
  selYear_ = y;
  selMonth_ = m;
  selDay_ = d;
  calViewYear_ = y;
  calViewMonth_ = m;
  syncDateTimeStrings();
  errorText_.clear();
}

void RemindersPanelWindow::shiftCalendarMonth(int deltaMonths) {
  int total = calViewYear_ * 12 + (calViewMonth_ - 1) + deltaMonths;
  if (total < 1970 * 12) total = 1970 * 12;
  if (total > 2100 * 12 + 11) total = 2100 * 12 + 11;
  calViewYear_ = total / 12;
  calViewMonth_ = (total % 12) + 1;
  if (activePicker_ == PickerKind::Calendar) {
    renderPopup();
  }
}

void RemindersPanelWindow::openPopup(PickerKind kind) {
  if (kind == PickerKind::None || !popupHwnd_ || !open_ || !formOpen_) {
    closePopup();
    return;
  }
  activePicker_ = kind;
  popHoveredId_ = -1;
  if (kind == PickerKind::Calendar) {
    calViewYear_ = selYear_;
    calViewMonth_ = selMonth_;
  } else if (kind == PickerKind::Time) {
    int h12 = selHour24_ % 12;
    if (h12 == 0) h12 = 12;
    hourScroll_ = std::clamp(h12 - 1 - 2, 0, 12 - 6);
    minScroll_ = std::clamp(selMinute_ - 2, 0, 60 - 6);
  }
  render();
  renderPopup();
  SetWindowPos(popupHwnd_, HWND_TOPMOST, popX_, popY_, popW_, popH_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void RemindersPanelWindow::closePopup() {
  const bool wasOpen = (activePicker_ != PickerKind::None);
  activePicker_ = PickerKind::None;
  popHoveredId_ = -1;
  popTrackingMouse_ = false;
  popHits_.clear();
  rcPopHourCol_ = RECT{};
  rcPopMinCol_ = RECT{};
  if (popupHwnd_) {
    ShowWindow(popupHwnd_, SW_HIDE);
  }
  if (wasOpen && open_ && hwnd_) {
    render();
  }
}

void RemindersPanelWindow::renderPopup() {
  if (!popupHwnd_ || activePicker_ == PickerKind::None) return;
  popHits_.clear();
  rcPopHourCol_ = RECT{};
  rcPopMinCol_ = RECT{};

  const float s = dpiScale_;
  const int pad = static_cast<int>(std::lround(8.0f * s));
  const int fBody = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);
  const int fTiny = ui::fontCaption(s);
  const int gap = static_cast<int>(std::lround(4.0f * s));

  int popCardW = 0;
  int popCardH = 0;
  RECT anchorRc{};
  bool alignRight = false;

  if (activePicker_ == PickerKind::Calendar) {
    const int weeks = weekRowCountR(calViewYear_, calViewMonth_);
    popCardW = static_cast<int>(std::lround(228.0f * s));
    popCardH = static_cast<int>(std::lround(static_cast<float>(93 + weeks * 28) * s));
    anchorRc = rcDateTrigger_;
    alignRight = false;
  } else {
    popCardW = static_cast<int>(std::lround(166.0f * s));
    popCardH = static_cast<int>(std::lround(176.0f * s));
    anchorRc = rcTimeTrigger_;
    alignRight = true;
  }

  popW_ = popCardW + pad * 2;
  popH_ = popCardH + pad * 2;

  const int trigLeft = posX_ + anchorRc.left;
  const int trigRight = posX_ + anchorRc.right;
  const int trigTop = posY_ + anchorRc.top;
  const int trigBottom = posY_ + anchorRc.bottom;

  int px = alignRight ? (trigRight - popCardW - pad) : (trigLeft - pad);
  int py = trigBottom + gap - pad;
  if (py + popH_ - pad > workArea_.bottom - 8) {
    py = trigTop - gap - popCardH - pad;
  }
  px = std::clamp<int>(px, workArea_.left + 4, std::max<int>(workArea_.left + 4, workArea_.right - popW_ - 4));
  py = std::clamp<int>(py, workArea_.top + 4, std::max<int>(workArea_.top + 4, workArea_.bottom - popH_ - 4));
  popX_ = px;
  popY_ = py;

  RmDib c(popW_, popH_);
  if (!c.valid()) return;

  c.drawCard(static_cast<float>(pad), static_cast<float>(pad), static_cast<float>(popCardW), static_cast<float>(popCardH), 10.0f * s, 8.0f * s);
  auto addPopHit = [&](const RECT& rc, int id) { popHits_.push_back({rc, id, -1}); };

  if (activePicker_ == PickerKind::Calendar) {
    const int cPad = static_cast<int>(std::lround(8.0f * s));
    const int cxL = pad + cPad;
    const int cxR = pad + popCardW - cPad;
    const int cInnerW = cxR - cxL;
    int cy = pad + cPad;

    // Month header: <  December 2026  >
    const int navBtn = static_cast<int>(std::lround(26.0f * s));
    auto drawNavBtn = [&](int x, const wchar_t* glyph, int id) {
      RECT rc{x, cy, x + navBtn, cy + navBtn};
      if (popHoveredId_ == id) {
        c.fillRR(static_cast<float>(x), static_cast<float>(cy), static_cast<float>(navBtn), static_cast<float>(navBtn), 6.0f * s, kHoverStrongBg);
      }
      c.drawText(glyph, rc, fBody, FW_SEMIBOLD, popHoveredId_ == id ? kInkPrimary : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addPopHit(rc, id);
    };
    drawNavBtn(cxL, L"\u2039", kIdPopCalPrev);
    drawNavBtn(cxR - navBtn, L"\u203A", kIdPopCalNext);
    c.drawText(formatMonthYearW(calViewYear_, calViewMonth_), RECT{cxL + navBtn, cy, cxR - navBtn, cy + navBtn}, fSmall, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    cy += navBtn + static_cast<int>(std::lround(4.0f * s));

    // Weekday row
    static constexpr const wchar_t* kWkNames[7] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"};
    const int cellW = cInnerW / 7;
    const int gridStartX = cxL + (cInnerW - cellW * 7) / 2;
    const int wkH = static_cast<int>(std::lround(16.0f * s));
    for (int wd = 0; wd < 7; ++wd) {
      c.drawText(kWkNames[wd], RECT{gridStartX + wd * cellW, cy, gridStartX + (wd + 1) * cellW, cy + wkH}, fTiny, FW_SEMIBOLD, kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    cy += wkH + static_cast<int>(std::lround(2.0f * s));

    // Day cells
    int todayY = 0, todayM = 0, todayD = 0;
    getTodayYmdR(todayY, todayM, todayD);
    const int firstDow = firstDayOfWeekR(calViewYear_, calViewMonth_);
    const int dim = daysInMonthR(calViewYear_, calViewMonth_);
    const int weeks = weekRowCountR(calViewYear_, calViewMonth_);
    const int cellH = static_cast<int>(std::lround(26.0f * s));
    const int cellGap = static_cast<int>(std::lround(2.0f * s));

    for (int d = 1; d <= dim; ++d) {
      const int slot = firstDow + (d - 1);
      const int row = slot / 7;
      const int col = slot % 7;
      const int dx = gridStartX + col * cellW + static_cast<int>(std::lround(1.0f * s));
      const int dy = cy + row * (cellH + cellGap);
      const int dw = cellW - static_cast<int>(std::lround(2.0f * s));
      RECT drc{dx, dy, dx + dw, dy + cellH};

      const bool isPast = compareYmdR(calViewYear_, calViewMonth_, d, todayY, todayM, todayD) < 0;
      const bool isToday = (calViewYear_ == todayY && calViewMonth_ == todayM && d == todayD);
      const bool isSel = (calViewYear_ == selYear_ && calViewMonth_ == selMonth_ && d == selDay_);
      const int ctrlId = kIdPopCalDayBase + d;
      const bool hov = (!isPast && popHoveredId_ == ctrlId);

      if (isSel) {
        c.fillRR(static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dw), static_cast<float>(cellH), 6.0f * s, hov ? kAmberHover : kAmber);
      } else if (hov) {
        c.fillRR(static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dw), static_cast<float>(cellH), 6.0f * s, kHoverStrongBg);
      } else if (isToday) {
        c.fillRRBorder(static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dw), static_cast<float>(cellH), 6.0f * s, 1.0f, kSurfaceInput, kAmberBorder);
      }
      wchar_t dBuf[8] = {};
      _snwprintf_s(dBuf, std::size(dBuf), static_cast<size_t>(-1), L"%d", d);
      RmArgb fg = isSel ? kWhite : (isPast ? kInkDim : (isToday ? kAmber : kInkPrimary));
      c.drawText(dBuf, drc, fSmall, (isSel || isToday) ? FW_SEMIBOLD : FW_NORMAL, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      if (!isPast) addPopHit(drc, ctrlId);
    }

    // Subtle divider + Today link on bottom right
    cy += weeks * (cellH + cellGap) - cellGap + static_cast<int>(std::lround(6.0f * s));
    c.fillRect(cxL, cy, cxR, cy + 1, kDivider);
    cy += static_cast<int>(std::lround(5.0f * s));
    const int todayW = static_cast<int>(std::lround(46.0f * s));
    const int todayH = static_cast<int>(std::lround(22.0f * s));
    RECT todayRc{cxR - todayW, cy, cxR, cy + todayH};
    if (popHoveredId_ == kIdPopCalToday) {
      c.fillRR(static_cast<float>(todayRc.left), static_cast<float>(todayRc.top), static_cast<float>(todayW), static_cast<float>(todayH), 5.0f * s, kHoverStrongBg);
    }
    c.drawText(L"Today", todayRc, fTiny, FW_SEMIBOLD, kAmber, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    addPopHit(todayRc, kIdPopCalToday);
  } else {
    // Minimal 3-column <input type="time"> scroller: Hour (01..12) | Minute (00..59) | AM/PM
    const int iPad = static_cast<int>(std::lround(6.0f * s));
    const int colGap = static_cast<int>(std::lround(4.0f * s));
    const int colTop = pad + iPad;
    const int colBot = pad + popCardH - iPad;
    const int rowH = static_cast<int>(std::lround(27.0f * s));
    const int visRows = 6;
    const int hrW = static_cast<int>(std::lround(50.0f * s));
    const int minW = static_cast<int>(std::lround(50.0f * s));
    const int apW = popCardW - iPad * 2 - hrW - minW - colGap * 2;

    const int hrX = pad + iPad;
    const int minX = hrX + hrW + colGap;
    const int apX = minX + minW + colGap;

    rcPopHourCol_ = RECT{hrX, colTop, hrX + hrW, colBot};
    rcPopMinCol_ = RECT{minX, colTop, minX + minW, colBot};

    // Subtle column dividers
    c.fillRect(hrX + hrW + colGap / 2, colTop + 2, hrX + hrW + colGap / 2 + 1, colBot - 2, kDivider);
    c.fillRect(minX + minW + colGap / 2, colTop + 2, minX + minW + colGap / 2 + 1, colBot - 2, kDivider);

    int h12Sel = selHour24_ % 12;
    if (h12Sel == 0) h12Sel = 12;
    const bool isPm = (selHour24_ >= 12);

    hourScroll_ = std::clamp(hourScroll_, 0, 12 - visRows);
    minScroll_ = std::clamp(minScroll_, 0, 60 - visRows);

    // Hour column (01..12)
    for (int i = 0; i < visRows; ++i) {
      const int hVal = hourScroll_ + i + 1;
      const int ry = colTop + i * rowH;
      RECT rc{hrX + 2, ry + 1, hrX + hrW - 2, ry + rowH - 1};
      const int ctrlId = kIdPopHourBase + hVal;
      const bool sel = (hVal == h12Sel);
      const bool hov = (popHoveredId_ == ctrlId);
      if (sel) {
        c.fillRR(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), 5.0f * s, hov ? kAmberHover : kAmber);
      } else if (hov) {
        c.fillRR(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), 5.0f * s, kHoverStrongBg);
      }
      wchar_t buf[8] = {};
      _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%02d", hVal);
      c.drawText(buf, rc, fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, sel ? kWhite : kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addPopHit(rc, ctrlId);
    }

    // Minute column (00..59)
    for (int i = 0; i < visRows; ++i) {
      const int mVal = minScroll_ + i;
      const int ry = colTop + i * rowH;
      RECT rc{minX + 2, ry + 1, minX + minW - 2, ry + rowH - 1};
      const int ctrlId = kIdPopMinBase + mVal;
      const bool sel = (mVal == selMinute_);
      const bool hov = (popHoveredId_ == ctrlId);
      if (sel) {
        c.fillRR(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), 5.0f * s, hov ? kAmberHover : kAmber);
      } else if (hov) {
        c.fillRR(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), 5.0f * s, kHoverStrongBg);
      }
      wchar_t buf[8] = {};
      _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%02d", mVal);
      c.drawText(buf, rc, fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, sel ? kWhite : kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addPopHit(rc, ctrlId);
    }

    // AM / PM column (2 stacked buttons)
    const int apBtnH = static_cast<int>(std::lround(28.0f * s));
    const int apGap = static_cast<int>(std::lround(4.0f * s));
    auto drawApBtn = [&](int y, const wchar_t* lbl, int id, bool sel) {
      RECT rc{apX + 2, y, apX + apW - 2, y + apBtnH};
      const bool hov = (popHoveredId_ == id);
      RmArgb bg = sel ? (hov ? kAmberHover : kAmber) : (hov ? kHoverStrongBg : kSurfaceCard);
      RmArgb bd = sel ? kAmber : kBorderSubtle;
      RmArgb fg = sel ? kWhite : kInkPrimary;
      c.fillRRBorder(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), 5.0f * s, 1.0f, bg, bd);
      c.drawText(lbl, rc, fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      addPopHit(rc, id);
    };
    drawApBtn(colTop + static_cast<int>(std::lround(2.0f * s)), L"AM", kIdPopAm, !isPm);
    drawApBtn(colTop + static_cast<int>(std::lround(2.0f * s)) + apBtnH + apGap, L"PM", kIdPopPm, isPm);
  }

  c.present(popupHwnd_, popX_, popY_);
}

void RemindersPanelWindow::openNewForm() {
  closePopup();
  const auto def = getDefaultReminderDateTime(currentEpochMs(), 10);
  formOpen_ = true;
  editingId_.clear();
  titleText_.clear();
  if (!parseYmdString(def.first, selYear_, selMonth_, selDay_)) {
    getTodayYmdR(selYear_, selMonth_, selDay_);
  }
  if (!parseHmString(def.second, selHour24_, selMinute_)) {
    selHour24_ = 12;
    selMinute_ = 0;
  }
  calViewYear_ = selYear_;
  calViewMonth_ = selMonth_;
  syncDateTimeStrings();
  earlyMinutes_ = 0;
  errorText_.clear();
  caretOn_ = true;
  computeLayout();
  render();
}

void RemindersPanelWindow::openEditForm(int itemIndex) {
  if (itemIndex < 0 || static_cast<size_t>(itemIndex) >= snap_.reminders.size()) return;
  closePopup();
  const auto& r = snap_.reminders[static_cast<size_t>(itemIndex)];
  formOpen_ = true;
  editingId_ = r.id;
  titleText_ = utf8ToW(r.title);
  if (!parseYmdString(r.dateStr, selYear_, selMonth_, selDay_)) {
    getTodayYmdR(selYear_, selMonth_, selDay_);
  }
  if (!parseHmString(r.timeStr, selHour24_, selMinute_)) {
    selHour24_ = 12;
    selMinute_ = 0;
  }
  calViewYear_ = selYear_;
  calViewMonth_ = selMonth_;
  syncDateTimeStrings();
  earlyMinutes_ = r.earlyReminderMinutes;
  errorText_.clear();
  caretOn_ = true;
  computeLayout();
  render();
}

void RemindersPanelWindow::closeForm() {
  closePopup();
  formOpen_ = false;
  editingId_.clear();
  errorText_.clear();
  computeLayout();
  render();
}

void RemindersPanelWindow::submitForm() {
  closePopup();
  syncDateTimeStrings();
  ReminderDraft draft;
  draft.title = wToUtf8(titleText_);
  draft.dateStr = wToUtf8(dateText_);
  draft.timeStr = wToUtf8(timeText_);
  draft.earlyReminderMinutes = earlyMinutes_;

  std::string err;
  bool ok = false;
  if (editingId_.empty()) {
    if (cb_.onCreate) ok = cb_.onCreate(draft, err);
  } else {
    if (cb_.onUpdate) ok = cb_.onUpdate(editingId_, draft, err);
  }

  if (ok) {
    formOpen_ = false;
    editingId_.clear();
    titleText_.clear();
    errorText_.clear();
  } else {
    errorText_ = err.empty() ? L"Check your reminder message, date, and time." : utf8ToW(err);
  }
  computeLayout();
  render();
}

void RemindersPanelWindow::pasteIntoTitle() {
  if (!OpenClipboard(hwnd_)) return;
  HANDLE hData = GetClipboardData(CF_UNICODETEXT);
  if (hData) {
    const auto* txt = static_cast<const wchar_t*>(GlobalLock(hData));
    if (txt) {
      for (size_t i = 0; txt[i] != L'\0' && static_cast<int>(titleText_.size()) < kMaxReminderTitleLen; ++i) {
        const wchar_t ch = txt[i];
        if (ch == L'\r') continue;
        if (ch == L'\n' || ch >= 32) titleText_.push_back(ch);
      }
      GlobalUnlock(hData);
      errorText_.clear();
    }
  }
  CloseClipboard();
  render();
}

void RemindersPanelWindow::render() {
  hits_.clear();
  rcDateTrigger_ = RECT{};
  rcTimeTrigger_ = RECT{};
  RmDib c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const int fBody = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);
  const int fTiny = ui::fontCaption(s);
  const int padX = static_cast<int>(std::lround(14.0f * s));
  const int xL = cardX_ + padX;
  const int xR = cardX_ + cardW_ - padX;
  const int innerW = xR - xL;
  const int64_t nowMs = currentEpochMs();

  c.drawCard(static_cast<float>(cardX_), static_cast<float>(cardY_), static_cast<float>(cardW_), static_cast<float>(cardH_), 14.0f * s, 12.0f * s);

  // Header tint strip (identical to Break Together & Anti-Distraction)
  c.fillRR(
      static_cast<float>(cardX_ + 2),
      static_cast<float>(cardY_ + 2),
      static_cast<float>(cardW_ - 4),
      static_cast<float>(40.0f * s),
      12.0f * s,
      kSurfaceHeader);
  c.fillRect(cardX_ + 2, cardY_ + static_cast<int>(std::lround(41.0f * s)), cardX_ + cardW_ - 2, cardY_ + static_cast<int>(std::lround(42.0f * s)), kDivider);

  auto addHit = [&](const RECT& rc, int id, int idx = -1) { hits_.push_back({rc, id, idx}); };
  auto drawPill = [&](int x, int y, int w, int h, const std::wstring& lbl, int id, bool sel, bool accent = false, int fontH = 0) {
    RECT rc{x, y, x + w, y + h};
    const bool hov = (hoveredId_ == id && hoveredIdx_ == -1);
    RmArgb bg = sel ? (accent ? kAmber : kSurfaceSel) : (hov ? kHoverStrongBg : kSurfaceCard);
    if (accent && sel && hov) bg = kAmberHover;
    RmArgb bd = sel ? (accent ? kAmber : kAmberBorder) : kBorderSubtle;
    RmArgb fg = sel ? (accent ? kWhite : kAmber) : kInkPrimary;
    c.fillRRBorder(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 6.0f * s, 1.0f, bg, bd);
    c.drawText(lbl, rc, fontH > 0 ? fontH : fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    addHit(rc, id);
  };
  auto drawSwitch = [&](int x, int y, bool on, int id) {
    const int sw = static_cast<int>(std::lround(34.0f * s));
    const int sh = static_cast<int>(std::lround(18.0f * s));
    RECT rc{x, y, x + sw, y + sh};
    const bool hov = (hoveredId_ == id);
    RmArgb bg = on ? (hov ? kAmberHover : kAmber) : (hov ? kSwitchOffHover : kSwitchOff);
    c.fillRR(static_cast<float>(x), static_cast<float>(y), static_cast<float>(sw), static_cast<float>(sh), sh * 0.5f, bg);
    const float kx = on ? (x + sw - sh * 0.5f) : (x + sh * 0.5f);
    c.fillCircle(kx, y + sh * 0.5f, sh * 0.36f, kWhite);
    addHit(rc, id);
  };

  int curY = cardY_ + static_cast<int>(std::lround(8.0f * s));

  // Header
  c.drawBellIcon(xL + 9.0f * s, curY + 13.0f * s, 9.8f * s, 1.55f * s, kAmberIcon);
  const wchar_t* headerTitle = !formOpen_ ? L"Reminders" : (editingId_.empty() ? L"New Reminder" : L"Edit Reminder");
  c.drawText(headerTitle, RECT{xL + static_cast<int>(24 * s), curY, xR - static_cast<int>(30 * s), curY + static_cast<int>(26 * s)}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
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

  // Footer geometry (full-width divider + 10px + 28px button + 10px)
  const int footY = cardY_ + cardH_ - static_cast<int>(std::lround(49.0f * s));

  if (formOpen_) {
    // ---- FORM MODE (scheduled list hidden; Date/Time open minimal floating popups) ----
    const int lblH = static_cast<int>(std::lround(18.0f * s));
    c.drawText(L"Message", RECT{xL, curY, xR - static_cast<int>(58 * s), curY + lblH}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    wchar_t cntBuf[32] = {};
    _snwprintf_s(cntBuf, std::size(cntBuf), static_cast<size_t>(-1), L"%zu/%d", countUtf8Codepoints(wToUtf8(titleText_)), kMaxReminderTitleLen);
    c.drawText(cntBuf, RECT{xR - static_cast<int>(58 * s), curY, xR, curY + lblH}, fTiny, FW_NORMAL, kInkDim, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    curY += lblH + static_cast<int>(std::lround(4.0f * s));

    // Message input box
    const int msgH = static_cast<int>(std::lround(50.0f * s));
    RECT msgRc{xL, curY, xR, curY + msgH};
    const bool msgFocused = (activePicker_ == PickerKind::None);
    c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(innerW), static_cast<float>(msgH), 6.0f * s, 1.0f, kSurfaceInput, msgFocused ? kAmberBorder : kBorderRim);
    const int padT = static_cast<int>(std::lround(7.0f * s));
    const int padSide = static_cast<int>(std::lround(9.0f * s));
    RECT textRc{xL + padSide, curY + padT, xR - padSide, curY + msgH - padT};
    if (titleText_.empty()) {
      c.drawText(L"Drink water, stretch shoulders...", textRc, fBody, FW_NORMAL, kInkDim, DT_LEFT | DT_TOP | DT_WORDBREAK);
      if (msgFocused && caretOn_) {
        const int cw = std::max(1, static_cast<int>(std::lround(1.5f * s)));
        c.fillRect(textRc.left - 1, textRc.top + 1, textRc.left - 1 + cw, textRc.top + static_cast<int>(16 * s), kAmber);
      }
    } else {
      c.drawText(titleText_, textRc, fBody, FW_NORMAL, kInkPrimary, DT_LEFT | DT_TOP | DT_WORDBREAK);
      if (msgFocused && caretOn_) {
        const std::wstring preview = singleLinePreview(titleText_);
        const int tw = measureTextWidth(preview, fBody, FW_NORMAL);
        const int avail = std::max(1, static_cast<int>(textRc.right - textRc.left));
        const int lineOffset = (tw > avail) ? 1 : 0;
        const int cx = std::min(static_cast<int>(textRc.right - 2), static_cast<int>(textRc.left) + (lineOffset ? (tw % avail) : tw) + 1);
        const int cy = static_cast<int>(textRc.top) + lineOffset * static_cast<int>(16 * s);
        const int cw = std::max(1, static_cast<int>(std::lround(1.5f * s)));
        c.fillRect(cx, cy + 1, cx + cw, std::min(static_cast<int>(textRc.bottom), cy + static_cast<int>(16 * s)), kAmber);
      }
    }
    addHit(msgRc, kIdInputTitle);
    curY += msgH + static_cast<int>(std::lround(10.0f * s));

    // Side-by-side Date & Time fields (exact Electron simplicity)
    const int halfGap = static_cast<int>(std::lround(8.0f * s));
    const int halfW = (innerW - halfGap) / 2;
    const int dtLblH = static_cast<int>(std::lround(16.0f * s));
    c.drawText(L"Date", RECT{xL, curY, xL + halfW, curY + dtLblH}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    c.drawText(L"Time", RECT{xL + halfW + halfGap, curY, xR, curY + dtLblH}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    curY += dtLblH + static_cast<int>(std::lround(4.0f * s));

    const int trigH = static_cast<int>(std::lround(30.0f * s));
    auto drawTrigger = [&](int x, int w, const std::wstring& lbl, bool active, bool isCal, int id) -> RECT {
      RECT rc{x, curY, x + w, curY + trigH};
      const bool hov = (hoveredId_ == id);
      RmArgb bg = active ? kSurfaceSel : (hov ? kHoverStrongBg : kSurfaceInput);
      RmArgb bd = (active || hov) ? kAmberBorder : kBorderRim;
      c.fillRRBorder(static_cast<float>(x), static_cast<float>(curY), static_cast<float>(w), static_cast<float>(trigH), 6.0f * s, 1.0f, bg, bd);
      if (isCal) {
        c.drawCalendarIcon(x + 13.0f * s, curY + trigH * 0.5f, 6.8f * s, 1.3f * s, active ? kAmber : kAmberIcon);
      } else {
        c.drawClockIcon(x + 13.0f * s, curY + trigH * 0.5f, 6.8f * s, 1.3f * s, active ? kAmber : kAmberIcon);
      }
      c.drawText(lbl, RECT{x + static_cast<int>(26 * s), curY, x + w - static_cast<int>(20 * s), curY + trigH}, fSmall, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      c.drawChevronDown(x + w - 11.0f * s, curY + trigH * 0.5f, 6.5f * s, 1.3f * s, active ? kAmber : kInkMuted);
      addHit(rc, id);
      return rc;
    };
    rcDateTrigger_ = drawTrigger(xL, halfW, formatFriendlyDateW(selYear_, selMonth_, selDay_), activePicker_ == PickerKind::Calendar, true, kIdDateTrigger);
    rcTimeTrigger_ = drawTrigger(xL + halfW + halfGap, innerW - halfW - halfGap, formatFriendlyTimeW(selHour24_, selMinute_), activePicker_ == PickerKind::Time, false, kIdTimeTrigger);
    curY += trigH + static_cast<int>(std::lround(10.0f * s));

    // Early heads-up pills
    const int hhRow = static_cast<int>(std::lround(26.0f * s));
    c.drawText(L"Heads-Up", RECT{xL, curY, xL + static_cast<int>(64 * s), curY + hhRow}, fBody, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
      const int pillGap = static_cast<int>(std::lround(4.0f * s));
      const int startX = xL + static_cast<int>(68 * s);
      const int availW = xR - startX;
      const int pillW = (availW - pillGap * 5) / 6;
      for (int i = 0; i < 6; ++i) {
        const int px = startX + i * (pillW + pillGap);
        drawPill(px, curY, pillW, hhRow, kEarlyLabels[i], kIdEarlyBase + i, earlyMinutes_ == kEarlyOpts[i], false, fSmall);
      }
    }
    curY += hhRow;

    if (!errorText_.empty()) {
      curY += static_cast<int>(std::lround(6.0f * s));
      c.drawText(errorText_, RECT{xL, curY, xR, curY + static_cast<int>(16 * s)}, fSmall, FW_NORMAL, kCoral, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // Footer (Cancel & Save reminder / Update)
    c.fillRect(cardX_ + 2, footY, cardX_ + cardW_ - 2, footY + 1, kDivider);
    const int btnH = static_cast<int>(std::lround(28.0f * s));
    const int btnY = cardY_ + cardH_ - static_cast<int>(std::lround(10.0f * s)) - btnH;
    const int cancelW = static_cast<int>(std::lround(70.0f * s));
    const int saveW = static_cast<int>(std::lround(106.0f * s));
    drawPill(xL, btnY, cancelW, btnH, L"Cancel", kIdCancelForm, false);
    drawPill(xR - saveW, btnY, saveW, btnH, editingId_.empty() ? L"Save Reminder" : L"Update", kIdSaveForm, true, true);
  } else {
    // ---- COMPACT LIST MODE ----
    const int rowHBar = static_cast<int>(std::lround(28.0f * s));
    const int btnW = static_cast<int>(std::lround(122.0f * s));
    drawPill(xL, curY, btnW, rowHBar, L"+ New Reminder", kIdNewToggle, true, true);
    const int swH = static_cast<int>(std::lround(18.0f * s));
    const int swX = xR - static_cast<int>(std::lround(36.0f * s));
    c.drawText(L"Desktop Alerts", RECT{xL + btnW + static_cast<int>(8 * s), curY, swX - static_cast<int>(8 * s), curY + rowHBar}, fBody, FW_NORMAL, kInkMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    drawSwitch(swX, curY + (rowHBar - swH) / 2, snap_.settings.desktopNotificationsEnabled, kIdToggleDesktop);
    curY += rowHBar + static_cast<int>(std::lround(10.0f * s));

    c.fillRect(xL, curY, xR, curY + 1, kDivider);
    curY += static_cast<int>(std::lround(8.0f * s));

    const int hh = static_cast<int>(std::lround(22.0f * s));
    const int disW = static_cast<int>(std::lround(98.0f * s));
    wchar_t hdr[64] = {};
    _snwprintf_s(hdr, std::size(hdr), static_cast<size_t>(-1), L"Scheduled (%zu)", snap_.reminders.size());
    c.drawText(hdr, RECT{xL, curY, xR - (snap_.missedCount > 0 ? disW + 6 : 0), curY + hh}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (snap_.missedCount > 0) {
      drawPill(xR - disW, curY, disW, hh, L"Dismiss Missed", kIdDismissAllMissed, false, false, fTiny);
    }
    curY += hh + static_cast<int>(std::lround(6.0f * s));

    const int rowH = static_cast<int>(std::lround(46.0f * s));
    const int rowGap = static_cast<int>(std::lround(6.0f * s));
    const int maxVisible = currentListMaxVisible();
    const int totalItems = static_cast<int>(snap_.reminders.size());
    scrollIdx_ = std::clamp(scrollIdx_, 0, std::max(0, totalItems - maxVisible));

    if (snap_.reminders.empty()) {
      const int boxH = static_cast<int>(std::lround(74.0f * s));
      c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(innerW), static_cast<float>(boxH), 8.0f * s, 1.0f, kSurfaceCard, kBorderSubtle);
      const int lineH = static_cast<int>(std::lround(17.0f * s));
      const int lineGap = static_cast<int>(std::lround(2.0f * s));
      const int midY = curY + boxH / 2;
      c.drawText(L"No reminders scheduled yet.", RECT{xL + 10, midY - lineH - lineGap / 2, xR - 10, midY - lineGap / 2}, fSmall, FW_NORMAL, kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      c.drawText(L"Click + New Reminder to set one.", RECT{xL + 10, midY + lineGap / 2, xR - 10, midY + lineH + lineGap / 2}, fSmall, FW_NORMAL, kInkDim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
      for (int vis = 0; vis < maxVisible && (scrollIdx_ + vis) < totalItems; ++vis) {
        const int idx = scrollIdx_ + vis;
        const auto& r = snap_.reminders[static_cast<size_t>(idx)];
        const bool isMissed = r.missed && !r.missedAcknowledged;
        const bool isShown = r.delivered && !isMissed;

        const RmArgb bd = isMissed ? kCoralBorder : kBorderSubtle;
        c.fillRRBorder(static_cast<float>(xL), static_cast<float>(curY), static_cast<float>(innerW), static_cast<float>(rowH), 8.0f * s, 1.0f, kSurfaceCard, bd);

        const RmArgb dotCol = isMissed ? kCoralDot : (isShown ? kInkDim : kAmber);
        c.fillCircle(xL + 12.0f * s, curY + rowH * 0.5f, 4.2f * s, dotCol);

        const int iconBtn = static_cast<int>(std::lround(28.0f * s));
        const int delX = xR - static_cast<int>(6 * s) - iconBtn;
        const int btnY = curY + (rowH - iconBtn) / 2;
        RECT delRc{delX, btnY, delX + iconBtn, btnY + iconBtn};
        const bool delHov = (hoveredId_ == kIdDeleteItem && hoveredIdx_ == idx);
        if (delHov) c.fillRR(static_cast<float>(delRc.left), static_cast<float>(delRc.top), static_cast<float>(iconBtn), static_cast<float>(iconBtn), 6.0f * s, kCoralBg);
        c.drawTrashIcon(static_cast<float>(delRc.left + delRc.right) * 0.5f, static_cast<float>(delRc.top + delRc.bottom) * 0.5f, 13.5f * s, 1.45f * s, delHov ? kCoral : kInkMuted);
        addHit(delRc, kIdDeleteItem, idx);

        int textRight = delX - static_cast<int>(6 * s);
        if (!r.delivered) {
          const int editX = delX - static_cast<int>(4 * s) - iconBtn;
          RECT editRc{editX, btnY, editX + iconBtn, btnY + iconBtn};
          const bool editHov = (hoveredId_ == kIdEditItem && hoveredIdx_ == idx);
          if (editHov) c.fillRR(static_cast<float>(editRc.left), static_cast<float>(editRc.top), static_cast<float>(iconBtn), static_cast<float>(iconBtn), 6.0f * s, kHoverStrongBg);
          c.drawPencilIcon(static_cast<float>(editRc.left + editRc.right) * 0.5f, static_cast<float>(editRc.top + editRc.bottom) * 0.5f, 13.5f * s, 1.45f * s, editHov ? kAmber : kInkMuted);
          addHit(editRc, kIdEditItem, idx);
          textRight = editX - static_cast<int>(6 * s);
        }

        const int tx = xL + static_cast<int>(24 * s);
        const std::wstring titlePreview = singleLinePreview(utf8ToW(r.title));
        c.drawText(titlePreview, RECT{tx, curY + static_cast<int>(5 * s), textRight, curY + static_cast<int>(23 * s)}, fBody, FW_SEMIBOLD, isShown ? kInkMuted : kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        std::wstring sub = utf8ToW(formatReminderTimeDisplay(r.scheduledAtMs, nowMs));
        if (isMissed) {
          sub += L"  \u00B7 Missed";
        } else if (isShown) {
          sub += L"  \u00B7 Shown";
        } else if (r.earlyReminderMinutes > 0) {
          sub += L"  \u00B7 " + utf8ToW(formatEarlyLabel(r.earlyReminderMinutes)) + L" early";
        }
        c.drawText(sub, RECT{tx, curY + static_cast<int>(24 * s), textRight, curY + static_cast<int>(40 * s)}, fTiny, isMissed ? FW_SEMIBOLD : FW_NORMAL, isMissed ? kCoral : kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        curY += rowH + rowGap;
      }
    }

    c.fillRect(cardX_ + 2, footY, cardX_ + cardW_ - 2, footY + 1, kDivider);
    const int btnH = static_cast<int>(std::lround(28.0f * s));
    const int doneW = static_cast<int>(std::lround(74.0f * s));
    const int btnY = cardY_ + cardH_ - static_cast<int>(std::lround(10.0f * s)) - btnH;
    std::wstring summary;
    if (snap_.missedCount > 0) {
      wchar_t buf[64] = {};
      _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%d missed \u00B7 %d upcoming", snap_.missedCount, snap_.upcomingCount);
      summary = buf;
    } else {
      wchar_t buf[64] = {};
      _snwprintf_s(buf, std::size(buf), static_cast<size_t>(-1), L"%d upcoming", snap_.upcomingCount);
      summary = buf;
    }
    c.drawText(summary, RECT{xL, btnY, xR - doneW - static_cast<int>(8 * s), btnY + btnH}, fTiny, FW_NORMAL, snap_.missedCount > 0 ? kCoral : kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawPill(xR - doneW, btnY, doneW, btnH, L"Done", kIdDone, true, true);
  }

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK RemindersPanelWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  auto* self = reinterpret_cast<RemindersPanelWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    self = static_cast<RemindersPanelWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self) self->hwnd_ = hwnd;
  }
  if (self) return self->handleMessage(hwnd, msg, wParam, lParam);
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK RemindersPanelWindow::popupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  auto* self = reinterpret_cast<RemindersPanelWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    self = static_cast<RemindersPanelWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self) self->popupHwnd_ = hwnd;
  }
  if (self) return self->handlePopupMessage(hwnd, msg, wParam, lParam);
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT RemindersPanelWindow::handlePopupMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
      if (!popTrackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        popTrackingMouse_ = true;
      }
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      int nh = -1;
      for (auto it = popHits_.rbegin(); it != popHits_.rend(); ++it) {
        if (mx >= it->rc.left && mx < it->rc.right && my >= it->rc.top && my < it->rc.bottom) {
          nh = it->id;
          break;
        }
      }
      if (nh != popHoveredId_) {
        popHoveredId_ = nh;
        renderPopup();
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      popTrackingMouse_ = false;
      if (popHoveredId_ != -1) {
        popHoveredId_ = -1;
        renderPopup();
      }
      return 0;

    case WM_MOUSEWHEEL: {
      if (activePicker_ == PickerKind::Time) {
        const short delta = GET_WHEEL_DELTA_WPARAM(wParam);
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &pt);
        const int step = (delta > 0) ? -1 : 1;
        if (PtInRect(&rcPopHourCol_, pt)) {
          hourScroll_ = std::clamp(hourScroll_ + step, 0, 12 - 6);
          renderPopup();
        } else if (PtInRect(&rcPopMinCol_, pt)) {
          minScroll_ = std::clamp(minScroll_ + step * 2, 0, 60 - 6);
          renderPopup();
        }
      }
      return 0;
    }

    case WM_LBUTTONDOWN: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      for (auto it = popHits_.rbegin(); it != popHits_.rend(); ++it) {
        if (mx >= it->rc.left && mx < it->rc.right && my >= it->rc.top && my < it->rc.bottom) {
          const int id = it->id;
          if (id == kIdPopCalPrev) {
            shiftCalendarMonth(-1);
          } else if (id == kIdPopCalNext) {
            shiftCalendarMonth(1);
          } else if (id == kIdPopCalToday) {
            int y = 0, m = 0, d = 0;
            getTodayYmdR(y, m, d);
            setSelectedYmd(y, m, d);
            closePopup();
          } else if (id >= kIdPopCalDayBase + 1 && id <= kIdPopCalDayBase + 31) {
            setSelectedYmd(calViewYear_, calViewMonth_, id - kIdPopCalDayBase);
            closePopup();
          } else if (id >= kIdPopHourBase + 1 && id <= kIdPopHourBase + 12) {
            const int h12 = id - kIdPopHourBase;
            const bool isPm = (selHour24_ >= 12);
            selHour24_ = (h12 % 12) + (isPm ? 12 : 0);
            syncDateTimeStrings();
            errorText_.clear();
            renderPopup();
            render();
          } else if (id >= kIdPopMinBase && id <= kIdPopMinBase + 59) {
            selMinute_ = id - kIdPopMinBase;
            syncDateTimeStrings();
            errorText_.clear();
            renderPopup();
            render();
          } else if (id == kIdPopAm) {
            if (selHour24_ >= 12) selHour24_ -= 12;
            syncDateTimeStrings();
            errorText_.clear();
            renderPopup();
            render();
          } else if (id == kIdPopPm) {
            if (selHour24_ < 12) selHour24_ += 12;
            syncDateTimeStrings();
            errorText_.clear();
            renderPopup();
            render();
          }
          return 0;
        }
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT RemindersPanelWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_TIMER:
      if (wParam == caretTimerId_ && open_ && formOpen_ && activePicker_ == PickerKind::None) {
        caretOn_ = !caretOn_;
        render();
      }
      return 0;

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      int nh = -1;
      int ni = -1;
      for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (mx >= it->rc.left && mx < it->rc.right && my >= it->rc.top && my < it->rc.bottom) {
          nh = it->id;
          ni = it->itemIndex;
          break;
        }
      }
      if (nh != hoveredId_ || ni != hoveredIdx_) {
        hoveredId_ = nh;
        hoveredIdx_ = ni;
        render();
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredId_ != -1 || hoveredIdx_ != -1) {
        hoveredId_ = -1;
        hoveredIdx_ = -1;
        render();
      }
      return 0;

    case WM_MOUSEWHEEL: {
      const short delta = GET_WHEEL_DELTA_WPARAM(wParam);
      // Forward wheel scrolling to floating Time popup even when WS_EX_NOACTIVATE keeps focus here.
      if (formOpen_ && activePicker_ == PickerKind::Time && popupHwnd_) {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(popupHwnd_, &pt);
        const int step = (delta > 0) ? -1 : 1;
        if (PtInRect(&rcPopHourCol_, pt)) {
          hourScroll_ = std::clamp(hourScroll_ + step, 0, 12 - 6);
          renderPopup();
          return 0;
        }
        if (PtInRect(&rcPopMinCol_, pt)) {
          minScroll_ = std::clamp(minScroll_ + step * 2, 0, 60 - 6);
          renderPopup();
          return 0;
        }
      }
      if (!formOpen_) {
        const int maxVisible = currentListMaxVisible();
        const int maxScroll = std::max(0, static_cast<int>(snap_.reminders.size()) - maxVisible);
        if (delta > 0) scrollIdx_ = std::max(0, scrollIdx_ - 1);
        else if (delta < 0) scrollIdx_ = std::min(maxScroll, scrollIdx_ + 1);
        render();
      }
      return 0;
    }

    case WM_LBUTTONDOWN: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (mx >= it->rc.left && mx < it->rc.right && my >= it->rc.top && my < it->rc.bottom) {
          const int id = it->id;
          const int idx = it->itemIndex;
          if (id == kIdClose || id == kIdDone) {
            close();
          } else if (id == kIdNewToggle) {
            openNewForm();
          } else if (id == kIdToggleDesktop) {
            if (cb_.onToggleDesktopNotifications) cb_.onToggleDesktopNotifications(!snap_.settings.desktopNotificationsEnabled);
          } else if (id == kIdInputTitle) {
            caretOn_ = true;
            closePopup();
          } else if (id == kIdDateTrigger) {
            if (activePicker_ == PickerKind::Calendar) closePopup();
            else openPopup(PickerKind::Calendar);
          } else if (id == kIdTimeTrigger) {
            if (activePicker_ == PickerKind::Time) closePopup();
            else openPopup(PickerKind::Time);
          } else if (id >= kIdEarlyBase && id < kIdEarlyBase + 6) {
            closePopup();
            earlyMinutes_ = kEarlyOpts[id - kIdEarlyBase];
            errorText_.clear();
            render();
          } else if (id == kIdCancelForm) {
            closeForm();
          } else if (id == kIdSaveForm) {
            submitForm();
          } else if (id == kIdDismissAllMissed) {
            if (cb_.onAcknowledgeMissed) cb_.onAcknowledgeMissed("");
          } else if (id == kIdEditItem) {
            openEditForm(idx);
          } else if (id == kIdDeleteItem && idx >= 0 && static_cast<size_t>(idx) < snap_.reminders.size()) {
            const std::string delId = snap_.reminders[static_cast<size_t>(idx)].id;
            if (editingId_ == delId) closeForm();
            if (cb_.onDelete) cb_.onDelete(delId);
          }
          return 0;
        }
      }
      // Clicking empty space inside the panel dismisses any open date/time popup.
      if (activePicker_ != PickerKind::None) {
        closePopup();
      }
      return 0;
    }

    case WM_KEYDOWN: {
      if (wParam == VK_ESCAPE) {
        if (activePicker_ != PickerKind::None) {
          closePopup();
        } else if (formOpen_) {
          closeForm();
        } else {
          close();
        }
        return 0;
      }
      if (!formOpen_ || activePicker_ != PickerKind::None) return 0;
      const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
      if (ctrl && (wParam == 'V' || wParam == 'v')) {
        pasteIntoTitle();
        return 0;
      }
      if (wParam == VK_BACK) {
        if (ctrl) titleText_.clear();
        else if (!titleText_.empty()) titleText_.pop_back();
        errorText_.clear();
        caretOn_ = true;
        render();
        return 0;
      }
      if (wParam == VK_RETURN) {
        if (shift) {
          if (static_cast<int>(titleText_.size()) < kMaxReminderTitleLen) {
            titleText_.push_back(L'\n');
            render();
          }
        } else {
          submitForm();
        }
        return 0;
      }
      return 0;
    }

    case WM_CHAR: {
      if (!formOpen_ || activePicker_ != PickerKind::None) return 0;
      const wchar_t ch = static_cast<wchar_t>(wParam);
      if (ch < 32) return 0;
      if (static_cast<int>(titleText_.size()) >= kMaxReminderTitleLen) return 0;
      titleText_.push_back(ch);
      errorText_.clear();
      caretOn_ = true;
      render();
      return 0;
    }

    case WM_ACTIVATE: {
      if (LOWORD(wParam) == WA_INACTIVE && open_) {
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - openedAt_).count();
        if (elapsedMs > 250) close();
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// ReminderBubbleWindow
// ============================================================================

ReminderBubbleWindow::~ReminderBubbleWindow() {
  destroy();
}

bool ReminderBubbleWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    std::function<void(const std::string& bubbleId)> onDismiss) {
  if (hwnd_) return true;
  onDismiss_ = std::move(onDismiss);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = ReminderBubbleWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kReminderBubbleClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kReminderBubbleClass,
      L"Ponpon Reminder Bubble",
      WS_POPUP,
      0, 0, winW_, winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void ReminderBubbleWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  visible_ = false;
}

void ReminderBubbleWindow::hide() {
  if (!visible_) return;
  visible_ = false;
  hovered_ = false;
  hoveredBtn_ = 0;
  currentBubbleId_.clear();
  lastAlphaByte_ = -1;
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void ReminderBubbleWindow::triggerDismiss() {
  if (currentBubbleId_.empty()) {
    hide();
    return;
  }
  const std::string id = currentBubbleId_;
  currentBubbleId_.clear();
  if (onDismiss_) onDismiss_(id);
}

void ReminderBubbleWindow::syncAndTick(
    const std::vector<ReminderBubbleItem>& queue,
    float anchorX,
    float anchorTopY,
    float anchorBottomY,
    const RECT& workArea,
    float dpiScale,
    bool petAvailable) {
  if (!hwnd_ || !petAvailable || queue.empty()) {
    hide();
    return;
  }

  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  const auto now = std::chrono::steady_clock::now();
  const auto& head = queue.front();
  const bool newItem = (head.id != currentBubbleId_);
  const bool countChanged = (static_cast<int>(queue.size()) != queueCount_);

  if (newItem) {
    currentBubbleId_ = head.id;
    currentItem_ = head;
    fadeElapsedMs_ = 0;
    elapsedHoverPausedMs_ = 0;
    durationMs_ = getBubbleAutoDismissMs(head.title);
    lastTick_ = now;
    lastAlphaByte_ = -1;
    hoveredBtn_ = 0;
  } else {
    const int dtMs = static_cast<int>(std::clamp<long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick_).count(), 0, 250));
    lastTick_ = now;
    // Fade-in always advances even if the cursor happens to start over the bubble.
    if (fadeElapsedMs_ < 200) {
      fadeElapsedMs_ += dtMs;
    }
    if (!hovered_) {
      elapsedHoverPausedMs_ += dtMs;
    }
    if (elapsedHoverPausedMs_ >= durationMs_) {
      triggerDismiss();
      return;
    }
  }
  queueCount_ = static_cast<int>(queue.size());

  // Dynamic height from wrapped title
  const int pad = static_cast<int>(std::lround(12.0f * s));
  const int tailH = static_cast<int>(std::lround(10.0f * s));
  cardW_ = static_cast<int>(std::lround(276.0f * s));
  const int msgTextW = cardW_ - static_cast<int>(std::lround(28.0f * s));
  const int msgH = std::clamp(measureWrappedHeight(utf8ToW(head.title), msgTextW, ui::fontBody(s), FW_SEMIBOLD), static_cast<int>(18 * s), static_cast<int>(76 * s));
  cardH_ = static_cast<int>(std::lround(74.0f * s)) + msgH;
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2 + tailH;

  int bx = static_cast<int>(std::lround(anchorX - winW_ * 0.5f));
  bx = std::clamp<int>(bx, workArea.left + 8, std::max<int>(workArea.left + 8, workArea.right - winW_ - 8));
  int by = static_cast<int>(std::lround(anchorTopY - winH_ + static_cast<int>(6 * s)));
  tailOnTop_ = false;
  if (by < workArea.top + 8) {
    by = static_cast<int>(std::lround(anchorBottomY - static_cast<int>(4 * s)));
    tailOnTop_ = true;
  }
  by = std::clamp<int>(by, workArea.top + 8, std::max<int>(workArea.top + 8, workArea.bottom - winH_ - 8));

  cardX_ = pad;
  cardY_ = tailOnTop_ ? (pad + tailH) : pad;
  tailOffsetX_ = clampfR(anchorX - static_cast<float>(bx), static_cast<float>(cardX_ + 22 * s), static_cast<float>(cardX_ + cardW_ - 22 * s));

  float alpha = 1.0f;
  if (fadeElapsedMs_ < 180) {
    const float u = static_cast<float>(fadeElapsedMs_) / 180.0f;
    alpha = 0.25f + 0.75f * (1.0f - (1.0f - u) * (1.0f - u));
  } else if (elapsedHoverPausedMs_ > durationMs_ - 450) {
    alpha = static_cast<float>(durationMs_ - elapsedHoverPausedMs_) / 450.0f;
  }
  alpha = clampfR(alpha, 0.0f, 1.0f);
  const int alphaByte = static_cast<int>(std::lround(alpha * 255.0f));
  const bool moved = (bx != posX_ || by != posY_);
  posX_ = bx;
  posY_ = by;

  if (!visible_) {
    visible_ = true;
    render(alpha);
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    lastAlphaByte_ = alphaByte;
  } else if (newItem || countChanged || std::abs(alphaByte - lastAlphaByte_) >= 4) {
    render(alpha);
    lastAlphaByte_ = alphaByte;
  } else if (moved) {
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_NOSIZE);
  }
}

void ReminderBubbleWindow::render(float alpha) {
  RmDib c(winW_, winH_);
  if (!c.valid()) return;
  const float s = dpiScale_;
  const int fBody = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);
  const int fTiny = ui::fontCaption(s);

  const float cx = static_cast<float>(cardX_);
  const float cy = static_cast<float>(cardY_);
  const float cw = static_cast<float>(cardW_);
  const float ch = static_cast<float>(cardH_);
  c.drawCard(cx, cy, cw, ch, 14.0f * s, 10.0f * s, kBubbleSurface, kBorderBubble, 1.4f, alpha);

  // Speech bubble tail pointing toward Ponpon
  const float tailHalf = 8.0f * s;
  const float tailLen = 9.0f * s;
  if (tailOnTop_) {
    c.fillTriangle(tailOffsetX_ - tailHalf, cy + 1.0f, tailOffsetX_ + tailHalf, cy + 1.0f, tailOffsetX_, cy - tailLen, kBorderBubble, alpha);
    c.fillTriangle(tailOffsetX_ - tailHalf + 1.8f, cy + 1.6f, tailOffsetX_ + tailHalf - 1.8f, cy + 1.6f, tailOffsetX_, cy - tailLen + 2.2f, kBubbleSurface, alpha);
  } else {
    c.fillTriangle(tailOffsetX_ - tailHalf, cy + ch - 1.0f, tailOffsetX_ + tailHalf, cy + ch - 1.0f, tailOffsetX_, cy + ch + tailLen, kBorderBubble, alpha);
    c.fillTriangle(tailOffsetX_ - tailHalf + 1.8f, cy + ch - 1.6f, tailOffsetX_ + tailHalf - 1.8f, cy + ch - 1.6f, tailOffsetX_, cy + ch + tailLen - 2.2f, kBubbleSurface, alpha);
  }

  const int padX = static_cast<int>(std::lround(14.0f * s));
  const int xL = cardX_ + padX;
  const int xR = cardX_ + cardW_ - padX;
  int curY = cardY_ + static_cast<int>(std::lround(10.0f * s));

  const bool isEarly = (currentItem_.kind == ReminderBubbleKind::Early);
  if (isEarly) {
    c.drawClockIcon(xL + 7.5f * s, curY + 9.0f * s, 6.8f * s, 1.4f * s, kSage, alpha);
    wchar_t tag[48] = {};
    _snwprintf_s(tag, std::size(tag), static_cast<size_t>(-1), L"UPCOMING \u00B7 %dM", currentItem_.earlyMinutes);
    c.drawText(tag, RECT{xL + static_cast<int>(19 * s), curY, xR - static_cast<int>(54 * s), curY + static_cast<int>(18 * s)}, fTiny, FW_BOLD, kSage, DT_LEFT | DT_VCENTER | DT_SINGLELINE, alpha);
  } else {
    c.drawBellIcon(xL + 7.5f * s, curY + 9.0f * s, 6.8f * s, 1.4f * s, kAmberIcon, alpha);
    c.drawText(L"REMINDER", RECT{xL + static_cast<int>(19 * s), curY, xR - static_cast<int>(54 * s), curY + static_cast<int>(18 * s)}, fTiny, FW_BOLD, kAmber, DT_LEFT | DT_VCENTER | DT_SINGLELINE, alpha);
  }

  // Close button
  const int bs = static_cast<int>(std::lround(20.0f * s));
  rcClose_ = RECT{xR - bs, curY - static_cast<int>(1 * s), xR, curY - static_cast<int>(1 * s) + bs};
  if (hoveredBtn_ == 1) {
    c.fillRR(static_cast<float>(rcClose_.left), static_cast<float>(rcClose_.top), static_cast<float>(bs), static_cast<float>(bs), 5.0f * s, kHoverStrongBg, alpha);
  }
  c.drawText(L"\u00D7", rcClose_, static_cast<int>(15 * s), FW_NORMAL, hoveredBtn_ == 1 ? kInkPrimary : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);

  // Queue counter badge 1/N
  if (queueCount_ > 1) {
    wchar_t qBuf[24] = {};
    _snwprintf_s(qBuf, std::size(qBuf), static_cast<size_t>(-1), L"1/%d", queueCount_);
    const int qw = static_cast<int>(std::lround(28.0f * s));
    const int qx = rcClose_.left - static_cast<int>(4 * s) - qw;
    c.fillRRBorder(static_cast<float>(qx), static_cast<float>(curY + 1), static_cast<float>(qw), static_cast<float>(16 * s), 6.0f * s, 1.0f, kAmberSoftBg, kAmberBorder, alpha);
    c.drawText(qBuf, RECT{qx, curY + 1, qx + qw, curY + static_cast<int>(17 * s)}, fTiny, FW_SEMIBOLD, kAmber, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);
  }

  curY += static_cast<int>(std::lround(24.0f * s));
  const int footH = static_cast<int>(std::lround(26.0f * s));
  const int msgBottom = cardY_ + cardH_ - footH - static_cast<int>(std::lround(10.0f * s));
  c.drawText(utf8ToW(currentItem_.title), RECT{xL, curY, xR, msgBottom}, fBody, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS, alpha);

  // Bottom bar: time + Dismiss pill
  const int fy = cardY_ + cardH_ - static_cast<int>(std::lround(10.0f * s)) - footH;
  const int disW = static_cast<int>(std::lround(68.0f * s));
  rcDismiss_ = RECT{xR - disW, fy, xR, fy + footH};
  const std::wstring timeStr = utf8ToW(formatReminderTimeDisplay(currentItem_.scheduledAtMs, currentEpochMs()));
  c.drawText(timeStr, RECT{xL, fy, rcDismiss_.left - static_cast<int>(8 * s), fy + footH}, fTiny, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE, alpha);
  c.fillRRBorder(static_cast<float>(rcDismiss_.left), static_cast<float>(rcDismiss_.top), static_cast<float>(disW), static_cast<float>(footH), 6.0f * s, 1.0f, hoveredBtn_ == 2 ? kAmberHover : kAmber, hoveredBtn_ == 2 ? kAmberHover : kAmber, alpha);
  c.drawText(L"Dismiss", rcDismiss_, fSmall, FW_SEMIBOLD, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK ReminderBubbleWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  auto* self = reinterpret_cast<ReminderBubbleWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    self = static_cast<ReminderBubbleWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self) self->hwnd_ = hwnd;
  }
  if (self) return self->handleMessage(hwnd, msg, wParam, lParam);
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ReminderBubbleWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      hovered_ = true;
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      int nb = 0;
      if (mx >= rcClose_.left && mx < rcClose_.right && my >= rcClose_.top && my < rcClose_.bottom) nb = 1;
      else if (mx >= rcDismiss_.left && mx < rcDismiss_.right && my >= rcDismiss_.top && my < rcDismiss_.bottom) nb = 2;
      if (nb != hoveredBtn_) {
        hoveredBtn_ = nb;
        render(1.0f);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      hovered_ = false;
      if (hoveredBtn_ != 0) {
        hoveredBtn_ = 0;
        render(1.0f);
      }
      return 0;
    case WM_LBUTTONDOWN: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      if ((mx >= rcClose_.left && mx < rcClose_.right && my >= rcClose_.top && my < rcClose_.bottom) ||
          (mx >= rcDismiss_.left && mx < rcDismiss_.right && my >= rcDismiss_.top && my < rcDismiss_.bottom)) {
        triggerDismiss();
      }
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// MissedReminderBadgeWindow
// ============================================================================

MissedReminderBadgeWindow::~MissedReminderBadgeWindow() {
  destroy();
}

bool MissedReminderBadgeWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    std::function<void(const std::string& id)> onAcknowledge) {
  if (hwnd_) return true;
  onAcknowledge_ = std::move(onAcknowledge);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = MissedReminderBadgeWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
  wc.lpszClassName = kMissedBadgeClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kMissedBadgeClass,
      L"Ponpon Missed Reminders",
      WS_POPUP,
      0, 0, winW_, winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void MissedReminderBadgeWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  visible_ = false;
}

void MissedReminderBadgeWindow::hide() {
  if (!visible_) return;
  visible_ = false;
  expanded_ = false;
  lastSignature_.clear();
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void MissedReminderBadgeWindow::syncAndPosition(
    const std::vector<ReminderItem>& missedUnacked,
    float anchorX,
    float anchorTopY,
    const RECT& workArea,
    float dpiScale,
    bool bubbleVisible,
    const RECT& bubbleRect) {
  if (!hwnd_ || missedUnacked.empty()) {
    hide();
    return;
  }
  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  items_ = missedUnacked;

  std::string sig = expanded_ ? "E|" : "C|";
  for (const auto& r : items_) sig += r.id + ";";
  const bool needsRender = (!visible_ || sig != lastSignature_);
  lastSignature_ = sig;

  const int pad = static_cast<int>(std::lround(10.0f * s));
  if (!expanded_) {
    const int pillW = static_cast<int>(std::lround((items_.size() == 1 ? 148.0f : 168.0f) * s));
    const int pillH = static_cast<int>(std::lround(28.0f * s));
    winW_ = pillW + pad * 2;
    winH_ = pillH + pad * 2;
  } else {
    const int shown = std::min<int>(4, static_cast<int>(items_.size()));
    const int cardW = static_cast<int>(std::lround(268.0f * s));
    const int cardH = static_cast<int>(std::lround((38.0f + shown * 42.0f) * s));
    winW_ = cardW + pad * 2;
    winH_ = cardH + pad * 2;
  }

  int bx = static_cast<int>(std::lround(anchorX - winW_ * 0.5f));
  int by = static_cast<int>(std::lround(anchorTopY - winH_ + static_cast<int>(4 * s)));
  if (bubbleVisible) {
    by = std::min(by, static_cast<int>(bubbleRect.top - winH_ + static_cast<int>(4 * s)));
  }
  bx = std::clamp<int>(bx, workArea.left + 8, std::max<int>(workArea.left + 8, workArea.right - winW_ - 8));
  by = std::clamp<int>(by, workArea.top + 8, std::max<int>(workArea.top + 8, workArea.bottom - winH_ - 8));

  const bool moved = (bx != posX_ || by != posY_);
  posX_ = bx;
  posY_ = by;

  if (!visible_) {
    visible_ = true;
    render();
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  } else if (needsRender) {
    render();
  } else if (moved) {
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_NOSIZE);
  }
}

void MissedReminderBadgeWindow::render() {
  hits_.clear();
  RmDib c(winW_, winH_);
  if (!c.valid()) return;
  const float s = dpiScale_;
  const int fSmall = ui::fontSmall(s);
  const int fTiny = ui::fontCaption(s);
  const int pad = static_cast<int>(std::lround(10.0f * s));

  if (!expanded_) {
    const float cw = static_cast<float>(winW_ - pad * 2);
    const float ch = static_cast<float>(winH_ - pad * 2);
    c.drawCard(static_cast<float>(pad), static_cast<float>(pad), cw, ch, ch * 0.5f, 8.0f * s, kBubbleSurface, hoveredHit_ == 0 ? kCoralBorder : kBorderBubble, 1.2f);
    c.fillCircle(pad + 13.0f * s, pad + ch * 0.5f, 3.8f * s, kCoralDot);
    wchar_t lbl[48] = {};
    if (items_.size() == 1) _snwprintf_s(lbl, std::size(lbl), static_cast<size_t>(-1), L"Missed Reminder");
    else _snwprintf_s(lbl, std::size(lbl), static_cast<size_t>(-1), L"%zu Missed Reminders", items_.size());
    c.drawText(lbl, RECT{pad + static_cast<int>(22 * s), pad, winW_ - pad - static_cast<int>(10 * s), winH_ - pad}, fSmall, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    hits_.push_back({RECT{pad, pad, winW_ - pad, winH_ - pad}, 1, ""});
  } else {
    const int cardW = winW_ - pad * 2;
    const int cardH = winH_ - pad * 2;
    c.drawCard(static_cast<float>(pad), static_cast<float>(pad), static_cast<float>(cardW), static_cast<float>(cardH), 12.0f * s, 9.0f * s, kBubbleSurface, kBorderBubble, 1.3f);

    const int xL = pad + static_cast<int>(12 * s);
    const int xR = pad + cardW - static_cast<int>(12 * s);
    int curY = pad + static_cast<int>(8 * s);
    c.fillCircle(xL + 4.0f * s, curY + 10.0f * s, 3.5f * s, kCoralDot);
    c.drawText(L"Missed Reminders", RECT{xL + static_cast<int>(13 * s), curY, xR - static_cast<int>(64 * s), curY + static_cast<int>(20 * s)}, fSmall, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT disAllRc{xR - static_cast<int>(62 * s), curY, xR, curY + static_cast<int>(20 * s)};
    c.drawText(L"Dismiss All", disAllRc, fTiny, FW_SEMIBOLD, hoveredHit_ == 1 ? kAmberHover : kAmber, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    hits_.push_back({disAllRc, 2, ""});
    // Allow clicking header text to collapse
    hits_.push_back({RECT{pad, pad, disAllRc.left, curY + static_cast<int>(20 * s)}, 1, ""});
    curY += static_cast<int>(std::lround(26.0f * s));
    c.fillRect(xL, curY, xR, curY + 1, kDivider);
    curY += static_cast<int>(std::lround(5.0f * s));

    const int shown = std::min<int>(4, static_cast<int>(items_.size()));
    const int64_t nowMs = currentEpochMs();
    for (int i = 0; i < shown; ++i) {
      const auto& r = items_[static_cast<size_t>(i)];
      const int rowH = static_cast<int>(std::lround(38.0f * s));
      const int bs = static_cast<int>(std::lround(20.0f * s));
      RECT xrc{xR - bs, curY + (rowH - bs) / 2, xR, curY + (rowH + bs) / 2};
      if (hoveredHit_ == (2 + i)) {
        c.fillRR(static_cast<float>(xrc.left), static_cast<float>(xrc.top), static_cast<float>(bs), static_cast<float>(bs), 5.0f * s, kCoralBg);
      }
      c.drawText(L"\u00D7", xrc, static_cast<int>(14 * s), FW_NORMAL, hoveredHit_ == (2 + i) ? kCoral : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      hits_.push_back({xrc, 3, r.id});

      c.drawText(singleLinePreview(utf8ToW(r.title)), RECT{xL, curY + 1, xrc.left - static_cast<int>(6 * s), curY + static_cast<int>(19 * s)}, fSmall, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      c.drawText(utf8ToW(formatReminderTimeDisplay(r.scheduledAtMs, nowMs)), RECT{xL, curY + static_cast<int>(19 * s), xrc.left - static_cast<int>(6 * s), curY + rowH - 2}, fTiny, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      curY += static_cast<int>(std::lround(42.0f * s));
    }
  }

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK MissedReminderBadgeWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  auto* self = reinterpret_cast<MissedReminderBadgeWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    self = static_cast<MissedReminderBadgeWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self) self->hwnd_ = hwnd;
  }
  if (self) return self->handleMessage(hwnd, msg, wParam, lParam);
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MissedReminderBadgeWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      int nh = -1;
      for (size_t i = 0; i < hits_.size(); ++i) {
        const auto& rc = hits_[i].rc;
        if (mx >= rc.left && mx < rc.right && my >= rc.top && my < rc.bottom) {
          nh = static_cast<int>(i);
          break;
        }
      }
      if (nh != hoveredHit_) {
        hoveredHit_ = nh;
        render();
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredHit_ != -1) {
        hoveredHit_ = -1;
        render();
      }
      return 0;
    case WM_LBUTTONDOWN: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      for (const auto& h : hits_) {
        if (mx >= h.rc.left && mx < h.rc.right && my >= h.rc.top && my < h.rc.bottom) {
          if (h.id == 1) {
            expanded_ = !expanded_;
            lastSignature_.clear();
          } else if (h.id == 2) {
            if (onAcknowledge_) onAcknowledge_("");
          } else if (h.id == 3) {
            if (onAcknowledge_) onAcknowledge_(h.reminderId);
          }
          return 0;
        }
      }
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace ponpon
