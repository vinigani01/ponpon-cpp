#include "win_break_ui.hpp"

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

constexpr wchar_t kSignpostClass[] = L"PonponBreakSignpostWnd";
constexpr wchar_t kSettingsClass[] = L"PonponBreakSettingsWnd";
constexpr wchar_t kToastClass[] = L"PonponBreakToastWnd";
constexpr wchar_t kStudyPropsClass[] = L"PonponStudyPropsWnd";

struct Argb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

// Shared Electron warm cream parchment & honey-amber palette
constexpr Argb kSurface = ui::asColor<Argb>(ui::kCreamCard);
constexpr Argb kSurfaceHeader = ui::asColor<Argb>(ui::kHeaderTint);
constexpr Argb kSurfaceCard = ui::asColor<Argb>(ui::kSubCard);
constexpr Argb kSurfaceCardSel = ui::asColor<Argb>(ui::kSoftAmber);
constexpr Argb kBorderRim = ui::asColor<Argb>(ui::kBorder);
constexpr Argb kBorderSubtle = ui::asColor<Argb>(ui::kBorderSubtle);
constexpr Argb kDivider = ui::asColor<Argb>(ui::kDivider);
constexpr Argb kHoverBg = ui::asColor<Argb>(ui::kHoverTint);
constexpr Argb kHoverStrongBg = ui::asColor<Argb>(ui::kHoverStrong);
constexpr Argb kSwitchOff = ui::asColor<Argb>(ui::kSwitchOff);
constexpr Argb kSwitchOffHover = ui::asColor<Argb>(ui::kSwitchOffHover);
constexpr Argb kTrackBg = ui::asColor<Argb>(ui::kTrackBg);
constexpr Argb kAmber = ui::asColor<Argb>(ui::kAmber);
constexpr Argb kAmberHover = ui::asColor<Argb>(ui::kAmberHover);
constexpr Argb kAmberAccent = ui::asColor<Argb>(ui::kAmberAccent);
constexpr Argb kAmberBorder = ui::asColor<Argb>(ui::kAmberBorder);
constexpr Argb kWhite = ui::asColor<Argb>(ui::kWhite);
constexpr Argb kEmerald = ui::asColor<Argb>(ui::kEmerald);
constexpr Argb kClockCol = ui::asColor<Argb>(ui::kIconClock);
constexpr Argb kDangerBg = ui::asColor<Argb>(ui::kRedBg);
constexpr Argb kDangerText = ui::asColor<Argb>(ui::kRed);
constexpr Argb kDangerBorder = ui::asColor<Argb>(ui::kRedBorder);
constexpr Argb kInkPrimary = ui::asColor<Argb>(ui::kInkPrimary);
constexpr Argb kInkMuted = ui::asColor<Argb>(ui::kInkMuted);
constexpr Argb kInkDark = ui::asColor<Argb>(ui::kInkPrimary);

// Electron wooden signpost colors
constexpr Argb kWoodBezel{180, 131, 80, 255};
constexpr Argb kWoodCream{245, 233, 212, 255};
constexpr Argb kWoodPlaqueTop{238, 216, 181, 255};
constexpr Argb kWoodPlaqueBot{222, 192, 142, 255};
constexpr Argb kWoodPlaqueBorder{157, 113, 69, 255};
constexpr Argb kWoodPostL{199, 149, 99, 255};
constexpr Argb kWoodPostM{165, 116, 68, 255};
constexpr Argb kWoodNotch{61, 41, 27, 255};
constexpr Argb kDialFocus{191, 93, 44, 255};
constexpr Argb kDialBreak{183, 105, 53, 255};
constexpr Argb kDialRim{150, 67, 28, 180};
constexpr Argb kRingFocus{201, 106, 53, 255};
constexpr Argb kRingBreak{122, 164, 107, 255};

constexpr float kPiLocal = 3.14159265358979323846f;

float clampfL(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float pax = px - ax;
  const float pay = py - ay;
  const float bax = bx - ax;
  const float bay = by - ay;
  const float denom = bax * bax + bay * bay;
  const float h = denom > 1e-6f ? clampfL((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
  return std::hypot(pax - bax * h, pay - bay * h);
}

float sdRoundedBox(float px, float py, float cx, float cy, float hw, float hh, float r) {
  const float rr = std::min(r, std::min(hw, hh));
  const float qx = std::abs(px - cx) - (hw - rr);
  const float qy = std::abs(py - cy) - (hh - rr);
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - rr;
}

std::wstring utf8ToWideLocal(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

HFONT createUiFont(int pxHeight, int weight) {
  HFONT f = CreateFontW(
      -pxHeight,
      0,
      0,
      0,
      weight,
      FALSE,
      FALSE,
      FALSE,
      DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,
      CLIP_DEFAULT_PRECIS,
      ANTIALIASED_QUALITY,
      DEFAULT_PITCH | FF_SWISS,
      L"Segoe UI Variable Text");
  if (!f) {
    f = CreateFontW(
        -pxHeight,
        0,
        0,
        0,
        weight,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_SWISS,
        L"Segoe UI");
  }
  return f;
}

struct Dib {
  int w = 0;
  int h = 0;
  HDC memDc = nullptr;
  HBITMAP bmp = nullptr;
  HBITMAP oldBmp = nullptr;
  uint32_t* px = nullptr;

  Dib(int width, int height) : w(std::max(1, width)), h(std::max(1, height)) {
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    memDc = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(nullptr, screen);

    void* bits = nullptr;
    bmp = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp && memDc && bits) {
      oldBmp = static_cast<HBITMAP>(SelectObject(memDc, bmp));
      px = static_cast<uint32_t*>(bits);
      std::memset(px, 0, static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    }
  }

  ~Dib() {
    if (memDc && oldBmp) SelectObject(memDc, oldBmp);
    if (bmp) DeleteObject(bmp);
    if (memDc) DeleteDC(memDc);
  }

  Dib(const Dib&) = delete;
  Dib& operator=(const Dib&) = delete;

  bool valid() const { return px != nullptr && memDc != nullptr; }

  void blend(int x, int y, uint8_t sr, uint8_t sg, uint8_t sb, float sa) {
    if (x < 0 || x >= w || y < 0 || y >= h || sa <= 0.001f) return;
    sa = std::min(1.0f, sa);
    uint32_t& dst = px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
    const float da = static_cast<float>((dst >> 24) & 0xFFu) / 255.0f;
    const float dr = static_cast<float>((dst >> 16) & 0xFFu) / 255.0f;
    const float dg = static_cast<float>((dst >> 8) & 0xFFu) / 255.0f;
    const float db = static_cast<float>(dst & 0xFFu) / 255.0f;

    const float inv = 1.0f - sa;
    const float outA = sa + da * inv;
    const float outR = (static_cast<float>(sr) / 255.0f) * sa + dr * inv;
    const float outG = (static_cast<float>(sg) / 255.0f) * sa + dg * inv;
    const float outB = (static_cast<float>(sb) / 255.0f) * sa + db * inv;

    const uint32_t a8 = static_cast<uint32_t>(std::clamp(std::lround(outA * 255.0f), 0l, 255l));
    const uint32_t r8 = static_cast<uint32_t>(std::clamp(std::lround(outR * 255.0f), 0l, 255l));
    const uint32_t g8 = static_cast<uint32_t>(std::clamp(std::lround(outG * 255.0f), 0l, 255l));
    const uint32_t b8 = static_cast<uint32_t>(std::clamp(std::lround(outB * 255.0f), 0l, 255l));
    dst = (a8 << 24) | (r8 << 16) | (g8 << 8) | b8;
  }

  void fillRR(float x, float y, float rw, float rh, float radius, Argb col, float alphaMul = 1.0f) {
    if (rw <= 0.0f || rh <= 0.0f) return;
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float fa = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBox(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * fa);
      }
    }
  }

  void fillRRGradV(float x, float y, float rw, float rh, float radius, Argb topC, Argb botC, Argb border, float borderW, float alphaMul = 1.0f) {
    if (rw <= 0.0f || rh <= 0.0f) return;
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float ba = (static_cast<float>(border.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      const float ty = clampfL((py + 0.5f - y) / std::max(1.0f, rh), 0.0f, 1.0f);
      const uint8_t fr = static_cast<uint8_t>(std::lround(topC.r + (botC.r - topC.r) * ty));
      const uint8_t fg = static_cast<uint8_t>(std::lround(topC.g + (botC.g - topC.g) * ty));
      const uint8_t fb = static_cast<uint8_t>(std::lround(topC.b + (botC.b - topC.b) * ty));
      const float fa = ((topC.a + (botC.a - topC.a) * ty) / 255.0f) * alphaMul;
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBox(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float outer = clampfL(0.5f - d, 0.0f, 1.0f);
        if (outer <= 0.001f) continue;
        const float inner = clampfL(0.5f - (d + borderW), 0.0f, 1.0f);
        if (inner > 0.001f) blend(pxI, py, fr, fg, fb, inner * fa);
        const float ring = std::max(0.0f, outer - inner);
        if (ring > 0.001f) blend(pxI, py, border.r, border.g, border.b, ring * ba);
      }
    }
  }

  void fillRRBorder(float x, float y, float rw, float rh, float radius, float borderW, Argb fill, Argb border, float alphaMul = 1.0f) {
    if (rw <= 0.0f || rh <= 0.0f) return;
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float fa = (static_cast<float>(fill.a) / 255.0f) * alphaMul;
    const float ba = (static_cast<float>(border.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = sdRoundedBox(pxI + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float outer = clampfL(0.5f - d, 0.0f, 1.0f);
        if (outer <= 0.001f) continue;
        const float inner = clampfL(0.5f - (d + borderW), 0.0f, 1.0f);
        if (inner > 0.001f) blend(pxI, py, fill.r, fill.g, fill.b, inner * fa);
        const float ring = std::max(0.0f, outer - inner);
        if (ring > 0.001f) blend(pxI, py, border.r, border.g, border.b, ring * ba);
      }
    }
  }

  void drawFluentCard(float x, float y, float rw, float rh, float radius, float borderW, float spread, Argb fill, Argb border, float alphaMul = 1.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const float sigma = std::max(2.0f, spread * 0.48f);
    const float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    const float sy = std::max(2.0f, spread * 0.24f);
    const float fa = (static_cast<float>(fill.a) / 255.0f) * alphaMul;
    const float ba = (static_cast<float>(border.a) / 255.0f) * alphaMul;

    for (int py = 0; py < h; ++py) {
      const float fy = py + 0.5f;
      for (int pxI = 0; pxI < w; ++pxI) {
        const float fx = pxI + 0.5f;
        const float d = sdRoundedBox(fx, fy, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        if (d > -1.0f) {
          const float ds = sdRoundedBox(fx, fy - sy, cx, cy, rw * 0.5f, rh * 0.5f, radius);
          if (ds > 0.0f && ds < spread) {
            const float g = std::exp(-ds * ds * inv2s2);
            blend(pxI, py, ui::kShadowR, ui::kShadowG, ui::kShadowB, g * 0.27f * alphaMul);
          }
        }
        const float outer = clampfL(0.5f - d, 0.0f, 1.0f);
        if (outer <= 0.001f) continue;
        const float sheen = clampfL(1.0f - (fy - y) / std::max(1.0f, rh), 0.0f, 1.0f);
        const uint8_t fr = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.r) + static_cast<int>(sheen * 2.0f)));
        const uint8_t fg = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.g) + static_cast<int>(sheen * 2.0f)));
        const uint8_t fb = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.b) + static_cast<int>(sheen * 2.0f)));
        blend(pxI, py, fr, fg, fb, outer * fa);
        const float inner = clampfL(0.5f - (d + borderW), 0.0f, 1.0f);
        const float ring = std::max(0.0f, outer - inner);
        if (ring > 0.001f) blend(pxI, py, border.r, border.g, border.b, ring * ba);
      }
    }
  }

  void drawCircleFill(float cx, float cy, float r, Argb col, float alphaMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = std::hypot(pxI + 0.5f - cx, py + 0.5f - cy) - r;
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void drawCircleStroke(float cx, float cy, float r, float thick, Argb col, float alphaMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - halfT - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + halfT + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - halfT - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + halfT + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float d = std::abs(std::hypot(pxI + 0.5f - cx, py + 0.5f - cy) - r) - halfT;
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void drawProgressArc(float cx, float cy, float r, float thick, float progress01, Argb col, float alphaMul = 1.0f) {
    const float p = clampfL(progress01, 0.0f, 1.0f);
    if (p <= 0.002f) return;
    const float halfT = thick * 0.5f;
    const float maxAngle = p * 2.0f * kPiLocal;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - r - halfT - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + halfT + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - r - halfT - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + halfT + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;

    const float endX = cx + r * std::sin(maxAngle);
    const float endY = cy - r * std::cos(maxAngle);
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float dx = (pxI + 0.5f) - cx;
        const float dy = (py + 0.5f) - cy;
        float ang = std::atan2(dx, -dy);
        if (ang < 0.0f) ang += 2.0f * kPiLocal;
        float d = 100.0f;
        if (ang <= maxAngle || p >= 0.999f) {
          d = std::abs(std::hypot(dx, dy) - r) - halfT;
        } else {
          const float dStart = std::hypot(dx, dy + r) - halfT;
          const float dEnd = std::hypot((pxI + 0.5f) - endX, (py + 0.5f) - endY) - halfT;
          d = std::min(dStart, dEnd);
        }
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void drawLine(float x0, float y0, float x1, float y1, float thick, Argb col, float alphaMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      for (int pxI = minX; pxI <= maxX; ++pxI) {
        const float d = sdSegment(pxI + 0.5f, py + 0.5f, x0, y0, x1, y1) - halfT;
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void drawTriangleRight(float cx, float cy, float halfH, float width, Argb col, float alphaMul = 1.0f) {
    const float x0 = cx - width * 0.42f;
    const float x1 = cx + width * 0.58f;
    const int minX = std::max(0, static_cast<int>(std::floor(x0 - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(x1 + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - halfH - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + halfH + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      const float fy = py + 0.5f;
      for (int pxI = minX; pxI <= maxX; ++pxI) {
        const float fx = pxI + 0.5f;
        const float t = clampfL((fx - x0) / std::max(0.5f, x1 - x0), 0.0f, 1.0f);
        const float span = halfH * (1.0f - t);
        const float dY = std::abs(fy - cy) - span;
        const float dX = std::max(x0 - fx, fx - x1);
        const float d = std::max(dX, dY);
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void drawTriangleDown(float tipX, float tipY, float baseW, float triH, Argb col, float alphaMul = 1.0f) {
    const float topY = tipY - triH;
    const int minX = std::max(0, static_cast<int>(std::floor(tipX - baseW * 0.5f - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(tipX + baseW * 0.5f + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(topY - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(tipY + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      const float fy = py + 0.5f;
      const float t = clampfL((tipY - fy) / std::max(0.5f, triH), 0.0f, 1.0f);
      const float halfW = baseW * 0.5f * t;
      for (int pxI = minX; pxI <= maxX; ++pxI) {
        const float fx = pxI + 0.5f;
        const float d = std::max(std::abs(fx - tipX) - halfW, std::max(topY - fy, fy - tipY));
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  struct Pt2 {
    float x;
    float y;
  };

  void fillEllipse(float cx, float cy, float rx, float ry, Argb col, float alphaMul = 1.0f) {
    if (rx <= 0.1f || ry <= 0.1f) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - rx - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + rx + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - ry - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + ry + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    const float invRx2 = 1.0f / (rx * rx);
    const float invRy2 = 1.0f / (ry * ry);
    for (int py = y0; py <= y1; ++py) {
      const float dy = (py + 0.5f) - cy;
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float dx = (pxI + 0.5f) - cx;
        const float q = dx * dx * invRx2 + dy * dy * invRy2;
        if (q > 1.35f) continue;
        // First-order approximate signed distance to ellipse boundary
        const float sq = std::sqrt(std::max(1e-6f, q));
        const float gx = dx * invRx2 / sq;
        const float gy = dy * invRy2 / sq;
        const float grad = std::hypot(gx, gy);
        const float d = (sq - 1.0f) / std::max(1e-4f, grad);
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void fillPolygonAA(const std::vector<Pt2>& pts, Argb col, float alphaMul = 1.0f) {
    if (pts.size() < 3) return;
    float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
    for (const auto& p : pts) {
      minX = std::min(minX, p.x);
      maxX = std::max(maxX, p.x);
      minY = std::min(minY, p.y);
      maxY = std::max(maxY, p.y);
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(minX - 1.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(maxX + 1.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY - 1.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(maxY + 1.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    const size_t n = pts.size();

    auto inside = [&](float sx, float sy) -> bool {
      bool in = false;
      for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float xi = pts[i].x, yi = pts[i].y;
        const float xj = pts[j].x, yj = pts[j].y;
        if (((yi > sy) != (yj > sy)) && (sx < (xj - xi) * (sy - yi) / (yj - yi) + xi)) {
          in = !in;
        }
      }
      return in;
    };

    // 2x2 subpixel supersampling for crisp curved page edges
    constexpr float kOff[2] = {0.25f, 0.75f};
    for (int py = y0; py <= y1; ++py) {
      for (int pxI = x0; pxI <= x1; ++pxI) {
        int hits = 0;
        for (int sy = 0; sy < 2; ++sy) {
          for (int sx = 0; sx < 2; ++sx) {
            if (inside(pxI + kOff[sx], py + kOff[sy])) ++hits;
          }
        }
        if (hits > 0) blend(pxI, py, col.r, col.g, col.b, (hits * 0.25f) * ba);
      }
    }
  }

  void strokePoly(const std::vector<Pt2>& pts, bool closed, float thick, Argb col, float alphaMul = 1.0f) {
    if (pts.size() < 2) return;
    const float halfT = thick * 0.5f;
    float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
    for (const auto& p : pts) {
      minX = std::min(minX, p.x);
      maxX = std::max(maxX, p.x);
      minY = std::min(minY, p.y);
      maxY = std::max(maxY, p.y);
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(minX - halfT - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(maxX + halfT + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY - halfT - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(maxY + halfT + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    const size_t segCount = closed ? pts.size() : (pts.size() - 1);
    for (int py = y0; py <= y1; ++py) {
      const float fy = py + 0.5f;
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float fx = pxI + 0.5f;
        float bestD = 1e6f;
        for (size_t i = 0; i < segCount; ++i) {
          const auto& a = pts[i];
          const auto& b = pts[(i + 1) % pts.size()];
          const float d = sdSegment(fx, fy, a.x, a.y, b.x, b.y);
          if (d < bestD) bestD = d;
        }
        const float cov = clampfL(0.5f - (bestD - halfT), 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  static void appendQuadBezier(std::vector<Pt2>& out, float x0, float y0, float cx, float cy, float x1, float y1, int steps = 12) {
    for (int i = 1; i <= steps; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(steps);
      const float u = 1.0f - t;
      out.push_back({u * u * x0 + 2.0f * u * t * cx + t * t * x1, u * u * y0 + 2.0f * u * t * cy + t * t * y1});
    }
  }

  void drawTextSS(const std::wstring& text, const RECT& rc, int fontPxHeight, int fontWeight, Argb col, UINT format, float alphaMul = 1.0f) {
    if (text.empty() || !valid()) return;
    const int rw = rc.right - rc.left;
    const int rh = rc.bottom - rc.top;
    if (rw <= 0 || rh <= 0) return;

    const int sw = rw * 2;
    const int sh = rh * 2;
    Dib mask(sw, sh);
    if (!mask.valid()) return;

    HFONT font = createUiFont(std::max(12, fontPxHeight * 2), fontWeight);
    if (!font) return;

    HFONT oldFont = static_cast<HFONT>(SelectObject(mask.memDc, font));
    SetBkMode(mask.memDc, OPAQUE);
    SetBkColor(mask.memDc, RGB(0, 0, 0));
    SetTextColor(mask.memDc, RGB(255, 255, 255));
    RECT local{0, 0, sw, sh};
    DrawTextW(mask.memDc, text.c_str(), static_cast<int>(text.size()), &local, format | DT_NOPREFIX);
    SelectObject(mask.memDc, oldFont);
    DeleteObject(font);

    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int y = 0; y < rh; ++y) {
      const int dy = rc.top + y;
      if (dy < 0 || dy >= h) continue;
      const size_t row0 = static_cast<size_t>(y * 2) * static_cast<size_t>(sw);
      const size_t row1 = row0 + static_cast<size_t>(sw);
      for (int x = 0; x < rw; ++x) {
        const int dx = rc.left + x;
        if (dx < 0 || dx >= w) continue;
        const size_t ox = static_cast<size_t>(x * 2);
        const uint32_t g00 = (mask.px[row0 + ox] >> 8) & 0xFFu;
        const uint32_t g10 = (mask.px[row0 + ox + 1u] >> 8) & 0xFFu;
        const uint32_t g01 = (mask.px[row1 + ox] >> 8) & 0xFFu;
        const uint32_t g11 = (mask.px[row1 + ox + 1u] >> 8) & 0xFFu;
        const uint32_t avg = (g00 + g10 + g01 + g11) >> 2;
        if (avg > 2u) {
          const float cov = static_cast<float>(avg) / 255.0f;
          blend(dx, dy, col.r, col.g, col.b, cov * baseA);
        }
      }
    }
  }

  void drawCrescentFill(float cx, float cy, float rOuter, float ox, float oy, float rInner, Argb col, float alphaMul = 1.0f) {
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - rOuter - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + rOuter + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - rOuter - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + rOuter + 2.0f)));
    const float ba = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      const float fy = py + 0.5f;
      for (int pxI = x0; pxI <= x1; ++pxI) {
        const float fx = pxI + 0.5f;
        const float dOut = std::hypot(fx - cx, fy - cy) - rOuter;
        const float dIn = std::hypot(fx - (cx + ox), fy - (cy + oy)) - rInner;
        const float d = std::max(dOut, -dIn);
        const float cov = clampfL(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blend(pxI, py, col.r, col.g, col.b, cov * ba);
      }
    }
  }

  void present(HWND hwnd, int screenX, int screenY) {
    if (!hwnd || !valid()) return;
    POINT dst{screenX, screenY};
    SIZE sz{w, h};
    POINT src{0, 0};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, nullptr, &dst, &sz, memDc, &src, 0, &bf, ULW_ALPHA);
  }
};

void drawClockIcon(Dib& c, float cx, float cy, float r, float t, Argb col) {
  c.drawCircleFill(cx, cy, r, col, 0.14f);
  c.drawCircleStroke(cx, cy, r, t, col);
  c.drawLine(cx, cy, cx, cy - r * 0.54f, t, col);
  c.drawLine(cx, cy, cx + r * 0.40f, cy + r * 0.22f, t, col);
}

void drawCloseX(Dib& c, float cx, float cy, float half, float t, Argb col) {
  c.drawLine(cx - half, cy - half, cx + half, cy + half, t, col);
  c.drawLine(cx + half, cy - half, cx - half, cy + half, t, col);
}

void drawToggleSwitch(Dib& c, float x, float cy, float tw, float th, bool on, bool hovered) {
  const float y = cy - th * 0.5f;
  const Argb trackFill = on ? (hovered ? kAmberHover : kAmber) : (hovered ? kSwitchOffHover : kSwitchOff);
  c.fillRR(x, y, tw, th, th * 0.5f, trackFill);
  const float kr = th * 0.36f;
  const float kx = on ? (x + tw - th * 0.5f) : (x + th * 0.5f);
  c.drawCircleFill(kx, cy, kr, kWhite);
}

std::wstring signpostLabelFor(const BreakEngineSnapshot& snap) {
  if (snap.phase == BreakPhase::Focus || snap.phase == BreakPhase::Break) {
    return utf8ToWideLocal(snap.formattedTime);
  }
  if (snap.phase == BreakPhase::FocusComplete) return L"Break";
  if (snap.phase == BreakPhase::BreakComplete) return L"Focus";
  return L"Start";
}

} // namespace

// ================= BreakSignpostWindow =================

BreakSignpostWindow::~BreakSignpostWindow() {
  destroy();
}

bool BreakSignpostWindow::create(HINSTANCE hInstance, HWND behindHwnd, BreakSignpostCallbacks callbacks) {
  if (hwnd_) return true;
  cb_ = std::move(callbacks);
  behindHwnd_ = behindHwnd;

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = BreakSignpostWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
  wc.lpszClassName = kSignpostClass;
  RegisterClassExW(&wc);

  // Create unowned so Win32 allows placing this topmost signpost strictly BEHIND
  // behindHwnd_ (the DX11 overlay containing the file drawer, Ponpon, and house).
  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kSignpostClass,
      L"",
      WS_POPUP,
      0,
      0,
      winW_,
      winH_,
      nullptr,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void BreakSignpostWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  behindHwnd_ = nullptr;
  shown_ = false;
  hovered_ = false;
  hoveredGear_ = false;
  trackingMouse_ = false;
  dragCandidate_ = false;
  dragging_ = false;
}

void BreakSignpostWindow::sync(
    const BreakEngineSnapshot& snap,
    const SignpostVisualState& anchor,
    int workLeft,
    int workTop,
    float dpiScale) {
  if (!hwnd_) return;
  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;

  if (!anchor.visible || anchor.opacity <= 0.01f) {
    if (shown_) {
      ShowWindow(hwnd_, SW_HIDE);
      shown_ = false;
      hovered_ = false;
      hoveredGear_ = false;
      lastAlphaByte_ = -1;
    }
    return;
  }

  winW_ = static_cast<int>(std::lround(128.0f * s));
  winH_ = static_cast<int>(std::lround(218.0f * s));
  dialCx_ = static_cast<int>(std::lround(52.0f * s));
  dialCy_ = static_cast<int>(std::lround(50.0f * s));
  dialR_ = static_cast<int>(std::lround(22.0f * s));
  gearCx_ = static_cast<int>(std::lround(88.0f * s));
  gearCy_ = dialCy_;
  gearR_ = static_cast<int>(std::lround(12.0f * s));

  const int sx = static_cast<int>(std::lround(static_cast<float>(workLeft) + anchor.x - dialCx_));
  const int sy = static_cast<int>(std::lround(static_cast<float>(workTop) + anchor.y - (winH_ - 6.0f * s) + anchor.liftOffsetPx));
  const int alphaByte = static_cast<int>(std::lround(clampfL(anchor.opacity, 0.0f, 1.0f) * 255.0f));
  const int progPermille = static_cast<int>(std::lround(clampfL(snap.progress01, 0.0f, 1.0f) * 200.0f)); // 0.5% steps
  const HWND zAfter = (behindHwnd_ && IsWindow(behindHwnd_)) ? behindHwnd_ : HWND_TOPMOST;

  cachedSnap_ = snap;
  const bool needRedraw =
      alphaByte != lastAlphaByte_ ||
      progPermille != lastProgPermille_ ||
      snap.phase != lastPhase_ ||
      snap.paused != lastPaused_ ||
      hovered_ != lastHovered_ ||
      hoveredGear_ != lastHoveredGear_ ||
      snap.formattedTime != lastLabel_;

  if (needRedraw) {
    lastAlphaByte_ = alphaByte;
    lastProgPermille_ = progPermille;
    lastPhase_ = snap.phase;
    lastPaused_ = snap.paused;
    lastHovered_ = hovered_;
    lastHoveredGear_ = hoveredGear_;
    lastLabel_ = snap.formattedTime;
    lastX_ = sx;
    lastY_ = sy;
    render(snap, anchor.opacity, sx, sy);
    SetWindowPos(hwnd_, zAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  } else if (sx != lastX_ || sy != lastY_) {
    lastX_ = sx;
    lastY_ = sy;
    SetWindowPos(hwnd_, zAfter, sx, sy, winW_, winH_, SWP_NOACTIVATE);
  }

  if (!shown_) {
    SetWindowPos(hwnd_, zAfter, sx, sy, winW_, winH_, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd_, zAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    shown_ = true;
  }
}

void BreakSignpostWindow::renderToBuffer(
    const BreakEngineSnapshot& snap,
    const SignpostVisualState& anchor,
    float dpiScale) {
  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;

  if (!anchor.visible || anchor.opacity <= 0.005f) {
    bufferVisible_ = false;
    bufferOpacity_ = 0.0f;
    hovered_ = false;
    hoveredGear_ = false;
    return;
  }

  winW_ = static_cast<int>(std::lround(128.0f * s));
  winH_ = static_cast<int>(std::lround(218.0f * s));
  dialCx_ = static_cast<int>(std::lround(52.0f * s));
  dialCy_ = static_cast<int>(std::lround(50.0f * s));
  dialR_ = static_cast<int>(std::lround(22.0f * s));
  gearCx_ = static_cast<int>(std::lround(88.0f * s));
  gearCy_ = dialCy_;
  gearR_ = static_cast<int>(std::lround(12.0f * s));

  clientX_ = anchor.x - static_cast<float>(dialCx_);
  clientY_ = anchor.y - (static_cast<float>(winH_) - 6.0f * s) + anchor.liftOffsetPx;
  bufferOpacity_ = clampfL(anchor.opacity, 0.0f, 1.0f);
  bufferVisible_ = true;

  const int progPermille = static_cast<int>(std::lround(clampfL(snap.progress01, 0.0f, 1.0f) * 200.0f));
  cachedSnap_ = snap;
  const bool needRedraw =
      pixels_.size() != static_cast<size_t>(winW_) * static_cast<size_t>(winH_) ||
      progPermille != lastProgPermille_ ||
      snap.phase != lastPhase_ ||
      snap.paused != lastPaused_ ||
      hovered_ != lastHovered_ ||
      hoveredGear_ != lastHoveredGear_ ||
      snap.formattedTime != lastLabel_;

  if (needRedraw) {
    lastProgPermille_ = progPermille;
    lastPhase_ = snap.phase;
    lastPaused_ = snap.paused;
    lastHovered_ = hovered_;
    lastHoveredGear_ = hoveredGear_;
    lastLabel_ = snap.formattedTime;
    Dib c(winW_, winH_);
    if (!c.valid()) return;
    // Render crisp at alpha=1.0; Dx11Renderer applies anchor.opacity smoothly on GPU.
    drawSignpostArt(&c, snap, 1.0f);
    pixels_.assign(c.px, c.px + static_cast<size_t>(winW_) * static_cast<size_t>(winH_));
    ++bufferVersion_;
  }
}

void BreakSignpostWindow::setHoverState(bool hoverBody, bool hoverGear) {
  const bool nextHover = hoverBody || hoverGear;
  hovered_ = nextHover;
  hoveredGear_ = hoverGear;
}

bool BreakSignpostWindow::hitTestClientGear(float cx, float cy) const {
  if (!bufferVisible_ || bufferOpacity_ <= 0.25f) return false;
  return hitTestGear(static_cast<int>(std::lround(cx - clientX_)), static_cast<int>(std::lround(cy - clientY_)));
}

bool BreakSignpostWindow::hitTestClientBody(float cx, float cy) const {
  if (!bufferVisible_ || bufferOpacity_ <= 0.25f) return false;
  return hitTestBody(static_cast<int>(std::lround(cx - clientX_)), static_cast<int>(std::lround(cy - clientY_)));
}

bool BreakSignpostWindow::hitTestClientPost(float cx, float cy) const {
  if (!bufferVisible_ || bufferOpacity_ <= 0.25f) return false;
  return hitTestPost(static_cast<int>(std::lround(cx - clientX_)), static_cast<int>(std::lround(cy - clientY_)));
}

void BreakSignpostWindow::render(const BreakEngineSnapshot& snap, float alpha, int screenX, int screenY) {
  Dib c(winW_, winH_);
  if (!c.valid()) return;
  drawSignpostArt(&c, snap, alpha);
  c.present(hwnd_, screenX, screenY);
}

void BreakSignpostWindow::drawSignpostArt(void* dibPtr, const BreakEngineSnapshot& snap, float alpha) {
  Dib& c = *static_cast<Dib*>(dibPtr);
  const float s = dpiScale_;
  const float cx = static_cast<float>(dialCx_);
  const float cy = static_cast<float>(dialCy_);
  const float dr = static_cast<float>(dialR_);

  // Ground contact shadow
  const float baseY = static_cast<float>(winH_) - 6.0f * s;
  c.fillRR(cx - 10.0f * s, baseY - 2.0f * s, 20.0f * s, 4.5f * s, 2.25f * s, Argb{45, 28, 16, 85}, alpha);

  // Wooden vertical post extending up from the ground
  const float plaqueW = 68.0f * s;
  const float plaqueH = 24.0f * s;
  const float plaqueX = cx - plaqueW * 0.5f;
  const float plaqueY = cy + dr + 3.0f * s;
  const float postW = 6.0f * s;
  const float postTop = plaqueY + plaqueH - 2.0f * s;
  c.fillRRGradV(cx - postW * 0.5f, postTop, postW, baseY - postTop + 1.0f, 1.0f, kWoodPostL, kWoodPostM, Argb{125, 82, 42, 140}, 1.0f, alpha);
  // Neck connector between dial and plaque
  c.fillRR(cx - postW * 0.5f, cy + dr - 2.0f * s, postW, 7.0f * s, 1.0f, kWoodPostM, alpha);

  // Subtle whisper pill on hover, paused, or break
  if (hovered_ || snap.paused || snap.phase == BreakPhase::Break) {
    const wchar_t* whisper = L"Focus";
    if (snap.paused) whisper = L"Paused";
    else if (snap.phase == BreakPhase::Break) whisper = L"Break";
    else if (snap.phase == BreakPhase::FocusComplete) whisper = L"Break Ready";
    else if (snap.phase == BreakPhase::BreakComplete) whisper = L"Focus Ready";
    const float pw = 70.0f * s;
    const float ph = 18.0f * s;
    const float px = cx - pw * 0.5f;
    const float py = cy - dr - ph - 6.0f * s;
    c.fillRRBorder(px, py, pw, ph, 6.0f * s, 1.0f, Argb{255, 250, 244, 236}, Argb{120, 78, 38, 65}, alpha);
    RECT wrc{static_cast<LONG>(px), static_cast<LONG>(py), static_cast<LONG>(px + pw), static_cast<LONG>(py + ph)};
    c.drawTextSS(whisper, wrc, static_cast<int>(std::lround(10.5f * s)), FW_SEMIBOLD, kInkDark, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);
  }

  // Dial drop shadow
  c.drawCircleFill(cx, cy + 2.5f * s, dr + 1.5f * s, Argb{20, 14, 10, 65}, alpha);

  // Concentric wooden bezel & cream face
  c.drawCircleFill(cx, cy, dr, kWoodCream, alpha);
  c.drawCircleStroke(cx, cy, dr - 1.0f * s, 2.0f * s, kWoodBezel, alpha);

  // Progress arc
  const bool isRunning = (snap.phase == BreakPhase::Focus || snap.phase == BreakPhase::Break);
  if (isRunning && snap.progress01 > 0.002f) {
    c.drawProgressArc(
        cx,
        cy,
        dr - 4.5f * s,
        4.2f * s,
        snap.progress01,
        snap.phase == BreakPhase::Break ? kRingBreak : kRingFocus,
        alpha);
  }

  // 12 o'clock wooden notch
  c.drawTriangleDown(cx, cy - dr + 6.0f * s, 5.4f * s, 4.0f * s, kWoodNotch, alpha);

  // Inner terracotta circle
  const float innerR = 14.5f * s * (hovered_ && !hoveredGear_ ? 1.05f : 1.0f);
  c.drawCircleFill(cx, cy, innerR, snap.phase == BreakPhase::Break ? kDialBreak : kDialFocus, alpha);
  c.drawCircleStroke(cx, cy, innerR, 1.0f, kDialRim, alpha);

  // Play / Pause glyph inside dial
  const bool showPause = isRunning && !snap.paused;
  if (showPause) {
    c.fillRR(cx - 4.5f * s, cy - 5.2f * s, 3.0f * s, 10.4f * s, 1.0f * s, kInkDark, alpha);
    c.fillRR(cx + 1.5f * s, cy - 5.2f * s, 3.0f * s, 10.4f * s, 1.0f * s, kInkDark, alpha);
  } else {
    c.drawTriangleRight(cx + 0.8f * s, cy, 5.4f * s, 8.6f * s, kInkDark, alpha);
  }

  // Hover settings gear button tucked beside the dial
  if (hovered_) {
    const float gx = static_cast<float>(gearCx_);
    const float gy = static_cast<float>(gearCy_);
    const float gr = static_cast<float>(gearR_);
    c.drawCircleFill(gx, gy + 1.5f * s, gr, Argb{15, 12, 9, 60}, alpha);
    c.drawCircleFill(gx, gy, gr, hoveredGear_ ? Argb{255, 255, 255, 250} : Argb{255, 250, 244, 242}, alpha);
    c.drawCircleStroke(gx, gy, gr, 1.0f, Argb{120, 78, 38, 70}, alpha);
    // Sliders glyph inside gear circle
    c.drawLine(gx - 5.0f * s, gy - 2.6f * s, gx + 5.0f * s, gy - 2.6f * s, 1.4f * s, kInkDark, alpha);
    c.drawCircleFill(gx - 1.5f * s, gy - 2.6f * s, 2.0f * s, kInkDark, alpha);
    c.drawLine(gx - 5.0f * s, gy + 2.6f * s, gx + 5.0f * s, gy + 2.6f * s, 1.4f * s, kInkDark, alpha);
    c.drawCircleFill(gx + 2.0f * s, gy + 2.6f * s, 2.0f * s, kInkDark, alpha);
  }

  // Wooden rectangular sign plaque
  c.fillRR(plaqueX, plaqueY + 1.8f * s, plaqueW, plaqueH, 4.0f * s, Argb{24, 16, 10, 58}, alpha);
  c.fillRRGradV(plaqueX, plaqueY, plaqueW, plaqueH, 4.0f * s, kWoodPlaqueTop, kWoodPlaqueBot, kWoodPlaqueBorder, 1.2f, alpha);
  RECT prc{static_cast<LONG>(plaqueX), static_cast<LONG>(plaqueY), static_cast<LONG>(plaqueX + plaqueW), static_cast<LONG>(plaqueY + plaqueH)};
  c.drawTextSS(signpostLabelFor(snap), prc, static_cast<int>(std::lround(13.5f * s)), FW_BOLD, kInkDark, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);
}

bool BreakSignpostWindow::hitTestGear(int x, int y) const {
  if (!hovered_) return false;
  return std::hypot(static_cast<float>(x - gearCx_), static_cast<float>(y - gearCy_)) <= static_cast<float>(gearR_ + 3);
}

bool BreakSignpostWindow::hitTestBody(int x, int y) const {
  const float s = dpiScale_;
  if (std::hypot(static_cast<float>(x - dialCx_), static_cast<float>(y - dialCy_)) <= static_cast<float>(dialR_ + 4)) return true;
  const float px0 = dialCx_ - 36.0f * s;
  const float px1 = dialCx_ + 36.0f * s;
  const float py0 = dialCy_ + dialR_ + 1.0f * s;
  const float py1 = py0 + 28.0f * s;
  if (x >= px0 && x <= px1 && y >= py0 && y <= py1) return true;
  return false;
}

bool BreakSignpostWindow::hitTestPost(int x, int y) const {
  const float s = dpiScale_;
  return std::abs(x - dialCx_) <= 8.0f * s &&
         y >= dialCy_ + dialR_ &&
         y <= static_cast<float>(winH_) - 4.0f * s;
}

LRESULT CALLBACK BreakSignpostWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<BreakSignpostWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<BreakSignpostWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT BreakSignpostWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_SETCURSOR:
      if (dragging_) {
        SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
        return TRUE;
      }
      break;

    case WM_LBUTTONDOWN: {
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);
      if (!hitTestGear(x, y) && (hitTestBody(x, y) || hitTestPost(x, y))) {
        SetCapture(hwnd);
        dragCandidate_ = true;
        dragging_ = false;
        POINT pt{};
        GetCursorPos(&pt);
        dragStartScreenX_ = pt.x;
        lastDragScreenX_ = pt.x;
      }
      return 0;
    }

    case WM_MOUSEMOVE: {
      if (dragCandidate_) {
        POINT pt{};
        GetCursorPos(&pt);
        const int thresh = static_cast<int>(std::lround(5.0f * dpiScale_));
        if (!dragging_ && std::abs(pt.x - dragStartScreenX_) > thresh) {
          dragging_ = true;
          SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
          if (hoveredGear_) {
            hoveredGear_ = false;
            lastHoveredGear_ = false;
            render(cachedSnap_, static_cast<float>(lastAlphaByte_) / 255.0f, lastX_, lastY_);
          }
        }
        if (dragging_) {
          const int dx = pt.x - lastDragScreenX_;
          lastDragScreenX_ = pt.x;
          if (dx != 0 && cb_.onDragHorizontal) {
            cb_.onDragHorizontal(static_cast<float>(dx));
          }
        }
        return 0;
      }
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);
      const bool nextGear = hitTestGear(x, y);
      const bool nextHover = nextGear || hitTestBody(x, y);
      if (nextHover != hovered_ || nextGear != hoveredGear_) {
        hovered_ = nextHover;
        hoveredGear_ = nextGear;
        lastHovered_ = hovered_;
        lastHoveredGear_ = hoveredGear_;
        render(cachedSnap_, static_cast<float>(lastAlphaByte_) / 255.0f, lastX_, lastY_);
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (!dragging_ && (hovered_ || hoveredGear_)) {
        hovered_ = false;
        hoveredGear_ = false;
        lastHovered_ = false;
        lastHoveredGear_ = false;
        render(cachedSnap_, static_cast<float>(lastAlphaByte_) / 255.0f, lastX_, lastY_);
      }
      return 0;

    case WM_LBUTTONUP: {
      const bool wasCandidate = dragCandidate_;
      const bool wasDragging = dragging_;
      dragCandidate_ = false;
      dragging_ = false;
      if (wasCandidate && GetCapture() == hwnd) {
        ReleaseCapture();
      }
      if (wasDragging) {
        return 0;
      }
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);
      if (hitTestGear(x, y)) {
        if (cb_.onOpenSettings) cb_.onOpenSettings();
      } else if (hitTestBody(x, y)) {
        if (cb_.onPrimaryClick) cb_.onPrimaryClick();
      }
      return 0;
    }

    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
      dragCandidate_ = false;
      dragging_ = false;
      return 0;

    case WM_RBUTTONUP:
      if (cb_.onOpenSettings) cb_.onOpenSettings();
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ================= BreakSettingsWindow =================

namespace {
enum SettingsControlId : int {
  kBtClose = 1,
  kBtPauseResume = 2,
  kBtSkip = 3,
  kBtEnd = 4,
  kBtStartNext = 5,
  kBtFocusMinus = 10,
  kBtFocusPlus = 11,
  kBtFocus15 = 12,
  kBtFocus25 = 13,
  kBtFocus45 = 14,
  kBtFocus60 = 15,
  kBtBreakMinus = 20,
  kBtBreakPlus = 21,
  kBtBreak3 = 22,
  kBtBreak5 = 23,
  kBtBreak10 = 24,
  kBtBreak15 = 25,
  kBtToggleAutoBreak = 40,
  kBtToggleActivities = 41,
  kBtToggleSignpost = 42,
  kBtCancel = 60,
  kBtSave = 61,
  kBtStart = 62,
};
} // namespace

BreakSettingsWindow::~BreakSettingsWindow() {
  destroy();
}

bool BreakSettingsWindow::create(HINSTANCE hInstance, HWND ownerHwnd, BreakSettingsCallbacks callbacks) {
  if (hwnd_) return true;
  cb_ = std::move(callbacks);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = BreakSettingsWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kSettingsClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kSettingsClass,
      L"Break Together",
      WS_POPUP,
      0,
      0,
      winW_,
      winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void BreakSettingsWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
  hits_.clear();
}

void BreakSettingsWindow::openNear(
    const ui::PanelAnchor& anchor,
    const BreakEngineSnapshot& snap) {
  if (!hwnd_) return;
  snap_ = snap;
  draft_ = snap.config;
  anchor_ = anchor;
  dpiScale_ = std::max(1.0f, anchor.dpiScale);
  lastWorkArea_ = RECT{anchor.workLeft, anchor.workTop, anchor.workRight, anchor.workBottom};
  hoveredId_ = -1;
  open_ = true;
  lastRenderPhase_ = snap.phase;
  lastRenderPaused_ = snap.paused;
  lastTimeRenderSec_ = static_cast<int>(snap.remainingMs / 1000);

  computeLayout();
  render();
  openedAt_ = std::chrono::steady_clock::now();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
}

void BreakSettingsWindow::updateSnapshot(const BreakEngineSnapshot& snap) {
  if (!open_) return;
  const int sec = static_cast<int>((snap.remainingMs + 999) / 1000);
  const bool wasActive = snap_.active && snap_.phase != BreakPhase::Idle;
  const bool isActive = snap.active && snap.phase != BreakPhase::Idle;
  snap_ = snap;
  bool resized = false;
  if (wasActive != isActive) {
    const int oldY = posY_;
    const int oldH = winH_;
    computeLayout();
    resized = (posY_ != oldY || winH_ != oldH);
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE);
  }
  if (resized || sec != lastTimeRenderSec_ || snap.phase != lastRenderPhase_ || snap.paused != lastRenderPaused_) {
    lastTimeRenderSec_ = sec;
    lastRenderPhase_ = snap.phase;
    lastRenderPaused_ = snap.paused;
    render();
  }
}

void BreakSettingsWindow::close() {
  if (!open_) return;
  open_ = false;
  hoveredId_ = -1;
  trackingMouse_ = false;
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
  if (cb_.onClosed) cb_.onClosed();
}

void BreakSettingsWindow::computeLayout() {
  const float s = dpiScale_;
  const int pad = static_cast<int>(std::lround(14.0f * s));
  const bool active = snap_.active && snap_.phase != BreakPhase::Idle;
  cardW_ = static_cast<int>(std::lround(ui::kPanelWidth * s));
  cardH_ = static_cast<int>(std::lround((active ? ui::kBreakPanelHeightActive : ui::kBreakPanelHeightIdle) * s));
  cardX_ = pad;
  cardY_ = pad;
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2;

  const ui::PanelPos pos = ui::computeAbovePonponRect(anchor_, cardX_, cardY_, cardW_, cardH_);
  posX_ = pos.x;
  posY_ = pos.y;
}

int BreakSettingsWindow::hitTest(int x, int y) const {
  for (const auto& h : hits_) {
    if (x >= h.rc.left && x < h.rc.right && y >= h.rc.top && y < h.rc.bottom) {
      return h.id;
    }
  }
  return -1;
}

void BreakSettingsWindow::render() {
  if (!hwnd_) return;
  hits_.clear();
  Dib c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const int fMain = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);
  const int mx = cardX_ + static_cast<int>(std::lround(14.0f * s));
  const int mw = cardW_ - static_cast<int>(std::lround(28.0f * s));
  const bool active = snap_.active && snap_.phase != BreakPhase::Idle;

  auto addHit = [&](int x, int y, int w, int h, int id) -> RECT {
    RECT rc{x, y, x + w, y + h};
    hits_.push_back({rc, id});
    return rc;
  };

  c.drawFluentCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      14.0f * s,
      1.1f,
      13.0f * s,
      kSurface,
      kBorderRim);

  // Warm Electron header tint strip
  c.fillRR(
      static_cast<float>(cardX_ + 2),
      static_cast<float>(cardY_ + 2),
      static_cast<float>(cardW_ - 4),
      static_cast<float>(40.0f * s),
      12.0f * s,
      kSurfaceHeader);

  // Header
  int cy = cardY_ + static_cast<int>(std::lround(8.0f * s));
  drawClockIcon(c, static_cast<float>(mx + 9.0f * s), static_cast<float>(cy + 13.0f * s), 7.6f * s, 1.5f * s, kClockCol);
  RECT titleRc{mx + static_cast<int>(std::lround(24.0f * s)), cy, mx + mw - static_cast<int>(std::lround(30.0f * s)), cy + static_cast<int>(std::lround(26.0f * s))};
  c.drawTextSS(L"Break Together", titleRc, fMain, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  const int closeSz = static_cast<int>(std::lround(26.0f * s));
  const RECT closeRc = addHit(mx + mw - closeSz, cy, closeSz, closeSz, kBtClose);
  if (hoveredId_ == kBtClose) {
    c.fillRR(static_cast<float>(closeRc.left), static_cast<float>(closeRc.top), static_cast<float>(closeSz), static_cast<float>(closeSz), 6.0f * s, kHoverStrongBg);
  }
  drawCloseX(c, (closeRc.left + closeRc.right) * 0.5f, (closeRc.top + closeRc.bottom) * 0.5f, 4.4f * s, 1.45f * s, hoveredId_ == kBtClose ? kInkPrimary : kInkMuted);

  cy = cardY_ + static_cast<int>(std::lround(42.0f * s));
  c.fillRR(static_cast<float>(cardX_ + 2), static_cast<float>(cy), static_cast<float>(cardW_ - 4), 1.0f, 0.5f, kDivider);
  cy += static_cast<int>(std::lround(active ? 8.0f * s : 10.0f * s));

  // Active session control card
  if (active) {
    const int boxH = static_cast<int>(std::lround(70.0f * s));
    c.fillRRBorder(static_cast<float>(mx), static_cast<float>(cy), static_cast<float>(mw), static_cast<float>(boxH), 9.0f * s, 1.0f, kSurfaceCard, kBorderSubtle);

    const std::wstring phaseW = utf8ToWideLocal(breakPhaseShortLabel(snap_.phase)) + (snap_.paused ? L" \u00B7 Paused" : L"");
    RECT pRc{mx + static_cast<int>(std::lround(10.0f * s)), cy + static_cast<int>(std::lround(6.0f * s)), mx + mw - static_cast<int>(std::lround(82.0f * s)), cy + static_cast<int>(std::lround(26.0f * s))};
    c.drawTextSS(phaseW, pRc, fMain, FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT tRc{mx + mw - static_cast<int>(std::lround(82.0f * s)), cy + static_cast<int>(std::lround(6.0f * s)), mx + mw - static_cast<int>(std::lround(10.0f * s)), cy + static_cast<int>(std::lround(26.0f * s))};
    c.drawTextSS(utf8ToWideLocal(snap_.formattedTime), tRc, fMain, FW_BOLD, snap_.phase == BreakPhase::Break ? kEmerald : kAmber, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    // Thin progress bar
    const float barX = static_cast<float>(mx + static_cast<int>(std::lround(10.0f * s)));
    const float barY = static_cast<float>(cy + static_cast<int>(std::lround(30.0f * s)));
    const float barW = static_cast<float>(mw - static_cast<int>(std::lround(20.0f * s)));
    c.fillRR(barX, barY, barW, 4.5f * s, 2.25f * s, kTrackBg);
    c.fillRR(barX, barY, std::max(2.0f, barW * clampfL(snap_.progress01, 0.0f, 1.0f)), 4.5f * s, 2.25f * s, snap_.phase == BreakPhase::Break ? kEmerald : kAmber);

    // Action buttons row
    const int by = cy + static_cast<int>(std::lround(40.0f * s));
    const int bh = static_cast<int>(std::lround(24.0f * s));
    const int bx0 = mx + static_cast<int>(std::lround(10.0f * s));
    const bool running = (snap_.phase == BreakPhase::Focus || snap_.phase == BreakPhase::Break);
    const int primaryId = running ? kBtPauseResume : kBtStartNext;
    const wchar_t* primaryLbl = running
        ? (snap_.paused ? L"Resume" : L"Pause")
        : (snap_.phase == BreakPhase::FocusComplete ? L"Start Break" : L"Start Focus");

    const RECT rP = addHit(bx0, by, static_cast<int>(std::lround(88.0f * s)), bh, primaryId);
    c.fillRR(static_cast<float>(rP.left), static_cast<float>(rP.top), static_cast<float>(rP.right - rP.left), static_cast<float>(bh), 6.0f * s, hoveredId_ == primaryId ? kAmberHover : kAmber);
    c.drawTextSS(primaryLbl, rP, fSmall, FW_SEMIBOLD, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const RECT rS = addHit(rP.right + static_cast<int>(std::lround(6.0f * s)), by, static_cast<int>(std::lround(72.0f * s)), bh, kBtSkip);
    c.fillRRBorder(static_cast<float>(rS.left), static_cast<float>(rS.top), static_cast<float>(rS.right - rS.left), static_cast<float>(bh), 6.0f * s, 1.0f, hoveredId_ == kBtSkip ? kHoverStrongBg : kWhite, kBorderRim);
    c.drawTextSS(L"Skip", rS, fSmall, FW_NORMAL, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const int endW = static_cast<int>(std::lround(62.0f * s));
    const RECT rE = addHit(mx + mw - static_cast<int>(std::lround(10.0f * s)) - endW, by, endW, bh, kBtEnd);
    c.fillRRBorder(static_cast<float>(rE.left), static_cast<float>(rE.top), static_cast<float>(endW), static_cast<float>(bh), 6.0f * s, 1.0f, hoveredId_ == kBtEnd ? kDangerBg : kWhite, hoveredId_ == kBtEnd ? kDangerBorder : kBorderSubtle);
    c.drawTextSS(L"End", rE, fSmall, FW_NORMAL, hoveredId_ == kBtEnd ? kDangerText : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    cy += boxH + static_cast<int>(std::lround(10.0f * s));
  }

  // Two-column Duration steppers + quick presets
  const int colGap = static_cast<int>(std::lround(12.0f * s));
  const int colW = (mw - colGap) / 2;
  const int stepH = static_cast<int>(std::lround(active ? 26.0f * s : 28.0f * s));
  const int presetH = static_cast<int>(std::lround(22.0f * s));
  const int labelToStep = static_cast<int>(std::lround(active ? 20.0f * s : 22.0f * s));
  const int stepToPreset = static_cast<int>(std::lround(active ? 4.0f * s : 5.0f * s));
  auto drawDurationCol = [&](int x, const wchar_t* title, int val, int idMinus, int idPlus, const int presets[4], const int presetIds[4]) {
    RECT lRc{x, cy, x + colW, cy + static_cast<int>(std::lround(18.0f * s))};
    c.drawTextSS(title, lRc, fMain, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    const int sy = cy + labelToStep;
    const int btnW = static_cast<int>(std::lround(28.0f * s));

    const RECT rM = addHit(x, sy, btnW, stepH, idMinus);
    c.fillRRBorder(static_cast<float>(rM.left), static_cast<float>(rM.top), static_cast<float>(btnW), static_cast<float>(stepH), 6.0f * s, 1.0f, hoveredId_ == idMinus ? kHoverStrongBg : kSurfaceCard, kBorderSubtle);
    c.drawTextSS(L"\u2212", rM, fMain, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    wchar_t vbuf[32] = {};
    _snwprintf_s(vbuf, std::size(vbuf), static_cast<size_t>(-1), L"%d min", val);
    RECT vRc{x + btnW, sy, x + colW - btnW, sy + stepH};
    c.fillRRBorder(static_cast<float>(vRc.left + 4), static_cast<float>(sy), static_cast<float>(vRc.right - vRc.left - 8), static_cast<float>(stepH), 6.0f * s, 1.0f, kWhite, kBorderRim);
    c.drawTextSS(vbuf, vRc, fMain, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const RECT rP = addHit(x + colW - btnW, sy, btnW, stepH, idPlus);
    c.fillRRBorder(static_cast<float>(rP.left), static_cast<float>(rP.top), static_cast<float>(btnW), static_cast<float>(stepH), 6.0f * s, 1.0f, hoveredId_ == idPlus ? kHoverStrongBg : kSurfaceCard, kBorderSubtle);
    c.drawTextSS(L"+", rP, fMain, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const int py = sy + stepH + stepToPreset;
    const int gap = static_cast<int>(std::lround(4.0f * s));
    const int pw = (colW - gap * 3) / 4;
    for (int i = 0; i < 4; ++i) {
      const int px = x + i * (pw + gap);
      const int w = (i == 3) ? (x + colW - px) : pw;
      const bool sel = (val == presets[i]);
      const RECT pr = addHit(px, py, w, presetH, presetIds[i]);
      c.fillRRBorder(
          static_cast<float>(pr.left),
          static_cast<float>(pr.top),
          static_cast<float>(w),
          static_cast<float>(presetH),
          6.0f * s,
          1.0f,
          sel ? kAmberAccent : (hoveredId_ == presetIds[i] ? kHoverStrongBg : kSurfaceCard),
          sel ? kAmberAccent : kBorderSubtle);
      wchar_t pbuf[16] = {};
      _snwprintf_s(pbuf, std::size(pbuf), static_cast<size_t>(-1), L"%d", presets[i]);
      c.drawTextSS(pbuf, pr, fSmall, sel ? FW_SEMIBOLD : FW_NORMAL, sel ? kWhite : kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  };

  const int fPresets[4] = {15, 25, 45, 60};
  const int fIds[4] = {kBtFocus15, kBtFocus25, kBtFocus45, kBtFocus60};
  const int bPresets[4] = {3, 5, 10, 15};
  const int bIds[4] = {kBtBreak3, kBtBreak5, kBtBreak10, kBtBreak15};
  drawDurationCol(mx, L"Focus", draft_.focusMinutes, kBtFocusMinus, kBtFocusPlus, fPresets, fIds);
  drawDurationCol(mx + colW + colGap, L"Break", draft_.breakMinutes, kBtBreakMinus, kBtBreakPlus, bPresets, bIds);

  cy += labelToStep + stepH + stepToPreset + presetH + static_cast<int>(std::lround(10.0f * s));

  c.fillRR(static_cast<float>(mx), static_cast<float>(cy), static_cast<float>(mw), 1.0f, 0.5f, kDivider);
  cy += static_cast<int>(std::lround(8.0f * s));

  // Toggles
  const int toggleRowH = static_cast<int>(std::lround(28.0f * s));
  const int toggleRowGap = static_cast<int>(std::lround(2.0f * s));
  auto drawToggleRow = [&](const wchar_t* label, bool on, int id) {
    const RECT r = addHit(mx, cy, mw, toggleRowH, id);
    RECT lrc{r.left, r.top, r.right - static_cast<int>(std::lround(46.0f * s)), r.bottom};
    c.drawTextSS(label, lrc, fMain, FW_NORMAL, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawToggleSwitch(c, static_cast<float>(r.right - static_cast<int>(std::lround(36.0f * s))), (r.top + r.bottom) * 0.5f, 34.0f * s, 18.0f * s, on, hoveredId_ == id);
    cy += toggleRowH + toggleRowGap;
  };

  drawToggleRow(L"Automatically Start Breaks", draft_.autoStartBreak, kBtToggleAutoBreak);
  drawToggleRow(L"Enable Break Activities", draft_.enableBreakActivities, kBtToggleActivities);
  drawToggleRow(L"Show Wooden Signpost", draft_.showSignpost, kBtToggleSignpost);

  // Footer
  const int fy = cardY_ + cardH_ - static_cast<int>(std::lround(38.0f * s));
  c.fillRR(static_cast<float>(cardX_ + 2), static_cast<float>(fy - 8.0f * s), static_cast<float>(cardW_ - 4), 1.0f, 0.5f, kDivider);
  const int fbh = static_cast<int>(std::lround(28.0f * s));
  const int fGap = static_cast<int>(std::lround(8.0f * s));
  int rx = mx + mw;

  if (!active) {
    const int wStart = static_cast<int>(std::lround(76.0f * s));
    rx -= wStart;
    const RECT rStart = addHit(rx, fy, wStart, fbh, kBtStart);
    c.fillRR(static_cast<float>(rStart.left), static_cast<float>(rStart.top), static_cast<float>(wStart), static_cast<float>(fbh), 7.0f * s, hoveredId_ == kBtStart ? kAmberHover : kAmber);
    c.drawTextSS(L"Start", rStart, fMain, FW_SEMIBOLD, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    rx -= fGap;
  }

  const int wSave = static_cast<int>(std::lround(68.0f * s));
  rx -= wSave;
  const RECT rSave = addHit(rx, fy, wSave, fbh, kBtSave);
  c.fillRRBorder(static_cast<float>(rSave.left), static_cast<float>(rSave.top), static_cast<float>(wSave), static_cast<float>(fbh), 7.0f * s, 1.0f, hoveredId_ == kBtSave ? kHoverStrongBg : kSurfaceCard, kBorderRim);
  c.drawTextSS(L"Save", rSave, fMain, FW_NORMAL, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  rx -= fGap;

  const int wCancel = static_cast<int>(std::lround(68.0f * s));
  rx -= wCancel;
  const RECT rCancel = addHit(rx, fy, wCancel, fbh, kBtCancel);
  if (hoveredId_ == kBtCancel) {
    c.fillRR(static_cast<float>(rCancel.left), static_cast<float>(rCancel.top), static_cast<float>(wCancel), static_cast<float>(fbh), 7.0f * s, kHoverBg);
  }
  c.drawTextSS(L"Cancel", rCancel, fMain, FW_NORMAL, kInkMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  c.present(hwnd_, posX_, posY_);
}

void BreakSettingsWindow::onActivateControl(int id) {
  switch (id) {
    case kBtClose:
    case kBtCancel:
      close();
      return;
    case kBtPauseResume:
      if (snap_.paused) {
        if (cb_.onResume) cb_.onResume();
      } else {
        if (cb_.onPause) cb_.onPause();
      }
      return;
    case kBtStartNext:
      if (snap_.phase == BreakPhase::FocusComplete) {
        if (cb_.onStartBreakNow) cb_.onStartBreakNow();
      } else {
        if (cb_.onStartFocusNow) cb_.onStartFocusNow();
      }
      return;
    case kBtSkip:
      if (cb_.onSkipPhase) cb_.onSkipPhase();
      return;
    case kBtEnd:
      if (cb_.onEndSession) cb_.onEndSession();
      return;
    case kBtFocusMinus: draft_.focusMinutes = std::max(1, draft_.focusMinutes - 5); break;
    case kBtFocusPlus: draft_.focusMinutes = std::min(120, draft_.focusMinutes + 5); break;
    case kBtFocus15: draft_.focusMinutes = 15; break;
    case kBtFocus25: draft_.focusMinutes = 25; break;
    case kBtFocus45: draft_.focusMinutes = 45; break;
    case kBtFocus60: draft_.focusMinutes = 60; break;
    case kBtBreakMinus: draft_.breakMinutes = std::max(1, draft_.breakMinutes - 1); break;
    case kBtBreakPlus: draft_.breakMinutes = std::min(60, draft_.breakMinutes + 1); break;
    case kBtBreak3: draft_.breakMinutes = 3; break;
    case kBtBreak5: draft_.breakMinutes = 5; break;
    case kBtBreak10: draft_.breakMinutes = 10; break;
    case kBtBreak15: draft_.breakMinutes = 15; break;
    case kBtToggleAutoBreak: draft_.autoStartBreak = !draft_.autoStartBreak; break;
    case kBtToggleActivities: draft_.enableBreakActivities = !draft_.enableBreakActivities; break;
    case kBtToggleSignpost: draft_.showSignpost = !draft_.showSignpost; break;
    case kBtSave: {
      const auto clean = sanitizeBreakConfig(draft_);
      if (cb_.onSaveConfig) cb_.onSaveConfig(clean, false);
      close();
      return;
    }
    case kBtStart: {
      const auto clean = sanitizeBreakConfig(draft_);
      if (cb_.onSaveConfig) cb_.onSaveConfig(clean, true);
      close();
      return;
    }
    default:
      return;
  }
  render();
}

LRESULT CALLBACK BreakSettingsWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<BreakSettingsWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<BreakSettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT BreakSettingsWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam) == WA_INACTIVE && open_) {
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - openedAt_).count();
        if (elapsedMs >= 140) {
          close();
        }
      }
      return 0;

    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        close();
        return 0;
      }
      break;

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit != hoveredId_) {
        hoveredId_ = hit;
        render();
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredId_ != -1) {
        hoveredId_ = -1;
        render();
      }
      return 0;

    case WM_LBUTTONUP: {
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit >= 0) {
        onActivateControl(hit);
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ================= BreakToastWindow =================

BreakToastWindow::~BreakToastWindow() {
  destroy();
}

bool BreakToastWindow::create(HINSTANCE hInstance, HWND ownerHwnd, BreakToastCallbacks callbacks) {
  if (hwnd_) return true;
  cb_ = std::move(callbacks);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = BreakToastWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kToastClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kToastClass,
      L"",
      WS_POPUP,
      0,
      0,
      winW_,
      winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void BreakToastWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  visible_ = false;
}

void BreakToastWindow::show(const BreakNotificationRecord& notif, const RECT& workArea, float dpiScale) {
  if (!hwnd_) return;
  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  notif_ = notif;
  shownSeqId_ = notif.seqId;
  titleW_ = utf8ToWideLocal(notif.titleUtf8);
  messageW_ = utf8ToWideLocal(notif.messageUtf8);
  visible_ = true;
  hoveredBtn_ = 0;
  shownAt_ = std::chrono::steady_clock::now();
  lastAlphaByte_ = -1;

  const int pad = static_cast<int>(std::lround(14.0f * s));
  cardW_ = static_cast<int>(std::lround(ui::kToastWidth * s));
  cardH_ = static_cast<int>(std::lround(ui::kToastHeight * s));
  cardX_ = pad;
  cardY_ = pad;
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2;

  posX_ = std::max<int>(workArea.left + 8, workArea.right - winW_ - static_cast<int>(std::lround(8.0f * s)));
  posY_ = std::max<int>(workArea.top + 8, workArea.bottom - winH_ - static_cast<int>(std::lround(8.0f * s)));

  render(0.05f);
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW | SWP_NOACTIVATE);
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void BreakToastWindow::hide() {
  if (!visible_) return;
  visible_ = false;
  trackingMouse_ = false;
  hoveredBtn_ = 0;
  lastAlphaByte_ = -1;
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void BreakToastWindow::tick(const RECT& workArea, float dpiScale) {
  if (!visible_ || !hwnd_) return;
  const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - shownAt_).count();

  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  posX_ = std::max<int>(workArea.left + 8, workArea.right - winW_ - static_cast<int>(std::lround(8.0f * s)));
  posY_ = std::max<int>(workArea.top + 8, workArea.bottom - winH_ - static_cast<int>(std::lround(8.0f * s)));

  const float fadeIn = clampfL(elapsed / 0.22f, 0.0f, 1.0f);
  const int alphaByte = static_cast<int>(std::lround(fadeIn * 255.0f));
  if (alphaByte != lastAlphaByte_) {
    lastAlphaByte_ = alphaByte;
    render(fadeIn);
  }
}

void BreakToastWindow::render(float alpha) {
  Dib c(winW_, winH_);
  if (!c.valid()) return;
  const float s = dpiScale_;

  c.drawFluentCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      12.0f * s,
      1.1f,
      12.0f * s,
      kSurface,
      kBorderRim,
      alpha);

  const int padX = static_cast<int>(std::lround(14.0f * s));
  const float iconCx = static_cast<float>(cardX_ + padX + 14.0f * s);
  const float iconCy = static_cast<float>(cardY_ + padX + 14.0f * s);
  c.fillRRBorder(iconCx - 14.0f * s, iconCy - 14.0f * s, 28.0f * s, 28.0f * s, 8.0f * s, 1.0f, kSurfaceHeader, kAmberBorder, alpha);
  drawClockIcon(c, iconCx, iconCy, 7.6f * s, 1.5f * s, kClockCol);

  const int textX = cardX_ + padX + static_cast<int>(std::lround(38.0f * s));
  const int textRight = cardX_ + cardW_ - padX;
  const int closeSz = static_cast<int>(std::lround(24.0f * s));
  rcCloseX_ = RECT{textRight - closeSz, cardY_ + padX - 2, textRight, cardY_ + padX - 2 + closeSz};
  if (hoveredBtn_ == 3) {
    c.fillRR(static_cast<float>(rcCloseX_.left), static_cast<float>(rcCloseX_.top), static_cast<float>(closeSz), static_cast<float>(closeSz), 5.0f * s, kHoverStrongBg, alpha);
  }
  drawCloseX(c, (rcCloseX_.left + rcCloseX_.right) * 0.5f, (rcCloseX_.top + rcCloseX_.bottom) * 0.5f, 4.2f * s, 1.4f * s, hoveredBtn_ == 3 ? kInkPrimary : kInkMuted);

  RECT tRc{textX, cardY_ + padX - 2, rcCloseX_.left - 4, cardY_ + padX + static_cast<int>(std::lround(18.0f * s))};
  c.drawTextSS(titleW_, tRc, ui::fontBody(s), FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, alpha);

  RECT mRc{textX, cardY_ + padX + static_cast<int>(std::lround(20.0f * s)), textRight, cardY_ + padX + static_cast<int>(std::lround(52.0f * s))};
  c.drawTextSS(messageW_, mRc, ui::fontSmall(s), FW_NORMAL, kInkMuted, DT_LEFT | DT_TOP | DT_WORDBREAK, alpha);

  // Action buttons
  const int bh = static_cast<int>(std::lround(26.0f * s));
  const int by = cardY_ + cardH_ - padX - bh;
  int bx = textX;
  rcPrimary_ = RECT{0, 0, 0, 0};
  if (notif_.kind == BreakNotificationKind::FocusComplete || notif_.kind == BreakNotificationKind::BreakComplete) {
    const int pw = static_cast<int>(std::lround(92.0f * s));
    rcPrimary_ = RECT{bx, by, bx + pw, by + bh};
    c.fillRR(static_cast<float>(bx), static_cast<float>(by), static_cast<float>(pw), static_cast<float>(bh), 6.0f * s, hoveredBtn_ == 1 ? kAmberHover : kAmber, alpha);
    const wchar_t* lbl = (notif_.kind == BreakNotificationKind::FocusComplete) ? L"Start Break" : L"Start Focus";
    c.drawTextSS(lbl, rcPrimary_, ui::fontSmall(s), FW_SEMIBOLD, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);
    bx += pw + static_cast<int>(std::lround(8.0f * s));
  }
  const int dw = static_cast<int>(std::lround(72.0f * s));
  rcDismiss_ = RECT{bx, by, bx + dw, by + bh};
  c.fillRRBorder(static_cast<float>(bx), static_cast<float>(by), static_cast<float>(dw), static_cast<float>(bh), 6.0f * s, 1.0f, hoveredBtn_ == 2 ? kHoverStrongBg : kSurfaceCard, kBorderRim, alpha);
  c.drawTextSS(L"Dismiss", rcDismiss_, ui::fontSmall(s), FW_NORMAL, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE, alpha);

  c.present(hwnd_, posX_, posY_);
}

int BreakToastWindow::hitTest(int x, int y) const {
  if (x >= rcPrimary_.left && x < rcPrimary_.right && y >= rcPrimary_.top && y < rcPrimary_.bottom) return 1;
  if (x >= rcDismiss_.left && x < rcDismiss_.right && y >= rcDismiss_.top && y < rcDismiss_.bottom) return 2;
  if (x >= rcCloseX_.left && x < rcCloseX_.right && y >= rcCloseX_.top && y < rcCloseX_.bottom) return 3;
  return 0;
}

LRESULT CALLBACK BreakToastWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<BreakToastWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<BreakToastWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT BreakToastWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit != hoveredBtn_) {
        hoveredBtn_ = hit;
        render(static_cast<float>(lastAlphaByte_ > 0 ? lastAlphaByte_ : 255) / 255.0f);
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredBtn_ != 0) {
        hoveredBtn_ = 0;
        render(static_cast<float>(lastAlphaByte_ > 0 ? lastAlphaByte_ : 255) / 255.0f);
      }
      return 0;

    case WM_LBUTTONUP: {
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit == 1) {
        const auto kind = notif_.kind;
        hide();
        if (kind == BreakNotificationKind::FocusComplete && cb_.onStartBreak) cb_.onStartBreak();
        else if (kind == BreakNotificationKind::BreakComplete && cb_.onStartFocus) cb_.onStartFocus();
      } else if (hit == 2 || hit == 3) {
        hide();
        if (cb_.onDismiss) cb_.onDismiss();
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ================= StudyPropsWindow =================

StudyPropsWindow::~StudyPropsWindow() {
  destroy();
}

bool StudyPropsWindow::create(HINSTANCE hInstance, HWND ownerHwnd) {
  if (hwnd_) return true;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = hInstance;
  wc.lpszClassName = kStudyPropsClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kStudyPropsClass,
      L"",
      WS_POPUP,
      0,
      0,
      winW_,
      winH_,
      ownerHwnd,
      nullptr,
      hInstance,
      nullptr);
  return hwnd_ != nullptr;
}

void StudyPropsWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  shown_ = false;
}

void StudyPropsWindow::sync(
    float amount,
    float pageFlip,
    float clockGlance,
    float petScreenX,
    float petFloorScreenY,
    float effScale,
    float,
    float timeSec) {
  if (!hwnd_) return;
  if (amount <= 0.02f) {
    if (shown_) {
      ShowWindow(hwnd_, SW_HIDE);
      shown_ = false;
      lastAlphaByte_ = -1;
      lastFlipStep_ = -1;
      lastGlanceStep_ = -1;
      lastSecTick_ = -1;
    }
    return;
  }

  // Exact Electron props scale & anchor relative to (petX, floorY)
  const float s = std::max(0.5f, effScale);
  dpiScale_ = s;
  winW_ = static_cast<int>(std::lround(136.0f * s));
  winH_ = static_cast<int>(std::lround(58.0f * s));
  const int sx = static_cast<int>(std::lround(petScreenX - 82.0f * s));
  const int sy = static_cast<int>(std::lround(petFloorScreenY - 40.0f * s));

  const int alphaByte = static_cast<int>(std::lround(clampfL(amount, 0.0f, 1.0f) * 255.0f));
  const int flipStep = static_cast<int>(std::lround(clampfL(pageFlip, 0.0f, 1.0f) * 32.0f));
  const int glanceStep = static_cast<int>(std::lround(clampfL(clockGlance, 0.0f, 1.0f) * 16.0f));
  // Smooth ~15 Hz sweep for the red second hand (matches Electron's continuous 12s sweep)
  const int secTick = static_cast<int>(std::floor(timeSec * 15.0f));

  const bool posChanged = (sx != lastX_ || sy != lastY_);
  const bool artChanged =
      alphaByte != lastAlphaByte_ ||
      flipStep != lastFlipStep_ ||
      glanceStep != lastGlanceStep_ ||
      secTick != lastSecTick_;

  if (artChanged || posChanged) {
    lastAlphaByte_ = alphaByte;
    lastFlipStep_ = flipStep;
    lastGlanceStep_ = glanceStep;
    lastSecTick_ = secTick;
    lastX_ = sx;
    lastY_ = sy;
    if (artChanged) {
      render(amount, pageFlip, clockGlance, timeSec);
    } else {
      SetWindowPos(hwnd_, HWND_TOPMOST, sx, sy, winW_, winH_, SWP_NOACTIVATE);
    }
  }

  if (!shown_) {
    SetWindowPos(hwnd_, HWND_TOPMOST, sx, sy, winW_, winH_, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    shown_ = true;
  }
}

void StudyPropsWindow::render(float alpha, float pageFlip, float clockGlance, float timeSec) {
  Dib c(winW_, winH_);
  if (!c.valid()) return;
  const float s = dpiScale_;
  const float petX = 82.0f * s;
  const float floorY = 40.0f * s;

  // 1. Miniature twin-bell alarm clock on Ponpon's LEFT side (port of overlay2d.ts:467-557)
  const float clockX = petX - 56.0f * s;
  const float clockY = floorY - 12.0f * s;
  const float clockR = 14.5f * s;

  // Contact shadow
  c.fillEllipse(clockX, floorY + 2.0f * s, 15.0f * s, 4.5f * s, Argb{68, 44, 24, 56}, alpha);

  // Little angled brass feet
  const float footW = std::max(1.6f, 2.2f * s);
  c.drawLine(clockX - 7.0f * s, clockY + clockR * 0.72f, clockX - 10.0f * s, floorY + 1.0f * s, footW, Argb{108, 66, 29, 255}, alpha);
  c.drawLine(clockX + 7.0f * s, clockY + clockR * 0.72f, clockX + 10.0f * s, floorY + 1.0f * s, footW, Argb{108, 66, 29, 255}, alpha);

  // Twin tilted top bells
  const float bellStrokeW = std::max(1.2f, 1.4f * s);
  for (int side : {-1, 1}) {
    const float bcx = clockX + side * 9.5f * s;
    const float bcy = clockY - clockR * 0.88f;
    const float rot = side * 0.48f;
    const float cs = std::cos(rot);
    const float sn = std::sin(rot);
    std::vector<Dib::Pt2> bell;
    bell.reserve(16);
    for (int i = 0; i <= 12; ++i) {
      const float ang = kPiLocal + (static_cast<float>(i) / 12.0f) * kPiLocal; // PI..2PI top dome
      const float lx = std::cos(ang) * 4.8f * s;
      const float ly = std::sin(ang) * 3.2f * s;
      bell.push_back({bcx + lx * cs - ly * sn, bcy + lx * sn + ly * cs});
    }
    c.fillPolygonAA(bell, Argb{217, 140, 69, 255}, alpha);
    c.strokePoly(bell, true, bellStrokeW, Argb{108, 66, 29, 255}, alpha);
  }

  // Warm golden glow when Ponpon glances over at the clock
  if (clockGlance > 0.1f) {
    const uint8_t ga = static_cast<uint8_t>(std::clamp(std::lround(0.28f * clockGlance * 255.0f), 0l, 255l));
    c.drawCircleFill(clockX, clockY, clockR + 5.0f * s, Argb{245, 194, 96, ga}, alpha);
  }

  // Copper body + dark outline
  const float bodyStrokeW = std::max(1.5f, 1.8f * s);
  c.drawCircleFill(clockX, clockY, clockR, Argb{201, 123, 56, 255}, alpha);
  c.drawCircleStroke(clockX, clockY, clockR, bodyStrokeW, Argb{94, 56, 24, 255}, alpha);

  // Cream dial
  c.drawCircleFill(clockX, clockY, clockR * 0.77f, Argb{255, 249, 239, 255}, alpha);

  // 4 cardinal ticks
  const float tickW = std::max(1.0f, 1.1f * s);
  for (int i = 0; i < 4; ++i) {
    const float ang = static_cast<float>(i) * (kPiLocal * 0.5f);
    c.drawLine(
        clockX + std::cos(ang) * clockR * 0.56f,
        clockY + std::sin(ang) * clockR * 0.56f,
        clockX + std::cos(ang) * clockR * 0.72f,
        clockY + std::sin(ang) * clockR * 0.72f,
        tickW,
        Argb{139, 99, 67, 255},
        alpha);
  }

  // Minute hand & sweeping terracotta second hand (exact Electron speeds)
  const float secAngle = (timeSec * kPiLocal * 2.0f) / 12.0f - kPiLocal * 0.5f;
  const float minAngle = (timeSec * kPiLocal * 2.0f) / 120.0f - kPiLocal * 0.5f;
  c.drawLine(
      clockX,
      clockY,
      clockX + std::cos(minAngle) * clockR * 0.44f,
      clockY + std::sin(minAngle) * clockR * 0.44f,
      std::max(1.3f, 1.6f * s),
      Argb{59, 36, 22, 255},
      alpha);
  c.drawLine(
      clockX,
      clockY,
      clockX + std::cos(secAngle) * clockR * 0.62f,
      clockY + std::sin(secAngle) * clockR * 0.62f,
      std::max(1.0f, 1.15f * s),
      Argb{212, 90, 40, 255},
      alpha);
  c.drawCircleFill(clockX, clockY, 1.7f * s, Argb{59, 36, 22, 255}, alpha);

  // 2. Miniature open book right in front of Ponpon's paws (port of overlay2d.ts:559-634)
  const float bookX = petX + 8.0f * s;
  const float bookY = floorY + 2.0f * s;
  const float pageW = 24.0f * s;
  const float pageH = 14.0f * s;

  // Wide contact shadow
  c.fillEllipse(bookX, bookY + 4.0f * s, 30.0f * s, 6.5f * s, Argb{68, 44, 24, 51}, alpha);

  // Warm trapezoid leather cover
  const std::vector<Dib::Pt2> cover = {
      {bookX - pageW - 2.0f * s, bookY - pageH + 2.0f * s},
      {bookX, bookY - pageH + 4.5f * s},
      {bookX + pageW + 2.0f * s, bookY - pageH + 2.0f * s},
      {bookX + pageW + 4.0f * s, bookY + 3.0f * s},
      {bookX, bookY + 5.0f * s},
      {bookX - pageW - 4.0f * s, bookY + 3.0f * s},
  };
  c.fillPolygonAA(cover, Argb{139, 77, 42, 255}, alpha);
  c.strokePoly(cover, true, std::max(1.2f, 1.4f * s), Argb{79, 41, 20, 255}, alpha);

  // Arched cream left & right open pages
  const Argb pageFill{252, 246, 234, 255};
  const Argb pageStroke{180, 148, 110, 255};
  const float pageStrokeW = std::max(0.9f, 1.0f * s);

  std::vector<Dib::Pt2> leftPage;
  leftPage.push_back({bookX, bookY - pageH + 4.0f * s});
  Dib::appendQuadBezier(leftPage, bookX, bookY - pageH + 4.0f * s, bookX - pageW * 0.5f, bookY - pageH - 1.0f * s, bookX - pageW, bookY - pageH + 2.0f * s);
  leftPage.push_back({bookX - pageW - 1.5f * s, bookY + 1.5f * s});
  Dib::appendQuadBezier(leftPage, bookX - pageW - 1.5f * s, bookY + 1.5f * s, bookX - pageW * 0.5f, bookY - 1.0f * s, bookX, bookY + 3.5f * s);
  c.fillPolygonAA(leftPage, pageFill, alpha);
  c.strokePoly(leftPage, true, pageStrokeW, pageStroke, alpha);

  std::vector<Dib::Pt2> rightPage;
  rightPage.push_back({bookX, bookY - pageH + 4.0f * s});
  Dib::appendQuadBezier(rightPage, bookX, bookY - pageH + 4.0f * s, bookX + pageW * 0.5f, bookY - pageH - 1.0f * s, bookX + pageW, bookY - pageH + 2.0f * s);
  rightPage.push_back({bookX + pageW + 1.5f * s, bookY + 1.5f * s});
  Dib::appendQuadBezier(rightPage, bookX + pageW + 1.5f * s, bookY + 1.5f * s, bookX + pageW * 0.5f, bookY - 1.0f * s, bookX, bookY + 3.5f * s);
  c.fillPolygonAA(rightPage, pageFill, alpha);
  c.strokePoly(rightPage, true, pageStrokeW, pageStroke, alpha);

  // Tiny soft ink lines angled to match the arched pages
  const float inkW = std::max(0.8f, 0.9f * s);
  const Argb inkCol{116, 86, 62, 115};
  for (int row = 0; row < 3; ++row) {
    const float ly = bookY - pageH * (0.68f - static_cast<float>(row) * 0.22f);
    c.drawLine(bookX - pageW * 0.78f, ly, bookX - pageW * 0.22f, ly + 0.8f * s, inkW, inkCol, alpha);
    c.drawLine(bookX + pageW * 0.22f, ly + 0.8f * s, bookX + pageW * 0.78f, ly, inkW, inkCol, alpha);
  }

  // Filled curved turning page sheet when pageFlip is active
  if (pageFlip > 0.01f && pageFlip < 0.99f) {
    const float fp = pageFlip;
    const float tipX = bookX + std::cos(fp * kPiLocal) * pageW * 0.88f;
    const float tipY = bookY - pageH * 0.45f - std::sin(fp * kPiLocal) * 11.0f * s;
    std::vector<Dib::Pt2> leaf;
    leaf.push_back({bookX, bookY - pageH + 4.0f * s});
    Dib::appendQuadBezier(leaf, bookX, bookY - pageH + 4.0f * s, bookX, tipY - 3.0f * s, tipX, tipY);
    leaf.push_back({bookX, bookY + 3.5f * s});
    c.fillPolygonAA(leaf, Argb{255, 250, 241, 255}, alpha);
    c.strokePoly(leaf, true, pageStrokeW, Argb{170, 136, 96, 255}, alpha);
  }

  c.present(hwnd_, lastX_, lastY_);
}

} // namespace ponpon
