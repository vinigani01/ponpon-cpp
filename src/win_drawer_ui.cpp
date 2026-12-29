#include "win_drawer_ui.hpp"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <vector>

#include "win_ole_drag.hpp"
#include "win_theme.hpp"

namespace ponpon {
namespace {

constexpr wchar_t kSpeechBubbleClass[] = L"PonponSpeechBubbleWnd";
constexpr wchar_t kDrawerPanelClass[] = L"PonponDrawerPanelWnd";
constexpr wchar_t kModernMenuClass[] = L"PonponModernMenuWnd";

struct ArgbColor {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

// Shared Electron warm cream parchment & honey-amber palette
constexpr ArgbColor kSurface = ui::asColor<ArgbColor>(ui::kCreamCard);
constexpr ArgbColor kSurfaceBubble = ui::asColor<ArgbColor>(ui::kCreamBubble);
constexpr ArgbColor kSurfaceHeader = ui::asColor<ArgbColor>(ui::kHeaderTint);
constexpr ArgbColor kSurfaceSub = ui::asColor<ArgbColor>(ui::kSubCard);
constexpr ArgbColor kBorderRim = ui::asColor<ArgbColor>(ui::kBorder);
constexpr ArgbColor kBorderBubble = ui::asColor<ArgbColor>(ui::kBorderBubble);
constexpr ArgbColor kBorderDragOk = ui::asColor<ArgbColor>(ui::kEmeraldBorder);
constexpr ArgbColor kDivider = ui::asColor<ArgbColor>(ui::kDivider);
constexpr ArgbColor kHoverBg = ui::asColor<ArgbColor>(ui::kHoverTint);
constexpr ArgbColor kHoverStrongBg = ui::asColor<ArgbColor>(ui::kHoverStrong);
constexpr ArgbColor kAccentFill = ui::asColor<ArgbColor>(ui::kAmberAccent);
constexpr ArgbColor kSoftAmberFill = ui::asColor<ArgbColor>(ui::kSoftAmber);
constexpr ArgbColor kAccentBorder = ui::asColor<ArgbColor>(ui::kAmberBorder);
constexpr ArgbColor kAccentText = ui::asColor<ArgbColor>(ui::kWhite);
constexpr ArgbColor kAmberInk = ui::asColor<ArgbColor>(ui::kAmber);
constexpr ArgbColor kDangerHoverBg = ui::asColor<ArgbColor>(ui::kRedBg);
constexpr ArgbColor kDangerText = ui::asColor<ArgbColor>(ui::kRed);
constexpr ArgbColor kDangerBorder = ui::asColor<ArgbColor>(ui::kRedBorder);
constexpr ArgbColor kInkPrimary = ui::asColor<ArgbColor>(ui::kInkPrimary);
constexpr ArgbColor kInkMuted = ui::asColor<ArgbColor>(ui::kInkMuted);
constexpr ArgbColor kInkDisabled = ui::asColor<ArgbColor>(ui::kInkDisabled);
constexpr ArgbColor kTrackBg = ui::asColor<ArgbColor>(ui::kTrackBg);
constexpr ArgbColor kSwitchOff = ui::asColor<ArgbColor>(ui::kSwitchOff);
constexpr ArgbColor kSwitchOffHover = ui::asColor<ArgbColor>(ui::kSwitchOffHover);
constexpr ArgbColor kCoralDot = ui::asColor<ArgbColor>(ui::kCoralDot);

// Electron Lucide-style icon accents
constexpr ArgbColor kColClock = ui::asColor<ArgbColor>(ui::kIconClock);
constexpr ArgbColor kColShield = ui::asColor<ArgbColor>(ui::kIconShield);
constexpr ArgbColor kColFolder = ui::asColor<ArgbColor>(ui::kIconFolder);
constexpr ArgbColor kColCookie = ui::asColor<ArgbColor>(ui::kIconCookie);
constexpr ArgbColor kColMoon = ui::asColor<ArgbColor>(ui::kIconMoon);
constexpr ArgbColor kColSparkle = ui::asColor<ArgbColor>(ui::kIconSparkle);
constexpr ArgbColor kColKick = ui::asColor<ArgbColor>(ui::kIconKick);
constexpr ArgbColor kColZoom = ui::asColor<ArgbColor>(ui::kIconZoom);
constexpr ArgbColor kColSun = ui::asColor<ArgbColor>(ui::kIconSun);
constexpr ArgbColor kColHide = ui::asColor<ArgbColor>(ui::kIconHide);
constexpr ArgbColor kColHouse = ui::asColor<ArgbColor>(ui::kIconHouse);
constexpr ArgbColor kColReset = ui::asColor<ArgbColor>(ui::kIconReset);
constexpr ArgbColor kColQuit = ui::asColor<ArgbColor>(ui::kIconQuit);
constexpr ArgbColor kColEmerald = ui::asColor<ArgbColor>(ui::kEmerald);

constexpr ArgbColor kColFileImg = ui::asColor<ArgbColor>(ui::kIconFileImg);
constexpr ArgbColor kColFileCode = ui::asColor<ArgbColor>(ui::kIconFileCode);
constexpr ArgbColor kColFileZip = ui::asColor<ArgbColor>(ui::kIconFileZip);
constexpr ArgbColor kColFileXls = ui::asColor<ArgbColor>(ui::kIconFileXls);
constexpr ArgbColor kColFileVid = ui::asColor<ArgbColor>(ui::kIconFileVid);
constexpr ArgbColor kColFileAud = ui::asColor<ArgbColor>(ui::kIconFileAud);
constexpr ArgbColor kColFileDoc = ui::asColor<ArgbColor>(ui::kIconFileDoc);
constexpr ArgbColor kColFileGeneric = ui::asColor<ArgbColor>(ui::kIconFileGeneric);

float clampf(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float pax = px - ax;
  const float pay = py - ay;
  const float bax = bx - ax;
  const float bay = by - ay;
  const float denom = bax * bax + bay * bay;
  const float h = denom > 1e-6f ? clampf((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
  return std::hypot(pax - bax * h, pay - bay * h);
}

float sdRoundedBox(float px, float py, float cx, float cy, float hw, float hh, float r) {
  const float rr = std::min(r, std::min(hw, hh));
  const float qx = std::abs(px - cx) - (hw - rr);
  const float qy = std::abs(py - cy) - (hh - rr);
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - rr;
}

float sdIsoscelesTriangleDown(float px, float py, float tipX, float tipY, float baseW, float h) {
  const float qx = std::abs(px - tipX);
  const float qy = tipY - py;
  const float hw = baseW * 0.5f;
  const float ex = -hw;
  const float ey = h;
  const float k1 = clampf(((qx - hw) * ex + (qy - h) * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
  const float bx = qx - clampf(qx, 0.0f, hw);
  const float by = qy - h;
  const float sx = qx - (hw + ex * k1);
  const float sy = qy - (h + ey * k1);
  const float s = (qy < h) ? -1.0f : 1.0f;
  const float dEdge = sx * sx + sy * sy;
  const float dBase = bx * bx + by * by;
  // Use exact signed test for inside
  const float d = std::sqrt(std::min(dEdge, dBase));
  const bool inside = (qy >= 0.0f && qy <= h && qx <= hw * (qy / std::max(1.0f, h)));
  (void)s;
  return inside ? -d : d;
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

struct DibCanvas {
  int w = 0;
  int h = 0;
  HDC memDc = nullptr;
  HBITMAP bmp = nullptr;
  HBITMAP oldBmp = nullptr;
  uint32_t* pixels = nullptr;

  DibCanvas(int width, int height) : w(std::max(1, width)), h(std::max(1, height)) {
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
      pixels = static_cast<uint32_t*>(bits);
      std::memset(pixels, 0, static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    }
  }

  ~DibCanvas() {
    if (memDc && oldBmp) SelectObject(memDc, oldBmp);
    if (bmp) DeleteObject(bmp);
    if (memDc) DeleteDC(memDc);
  }

  DibCanvas(const DibCanvas&) = delete;
  DibCanvas& operator=(const DibCanvas&) = delete;

  bool valid() const { return pixels != nullptr && memDc != nullptr; }

  void blendPixel(int x, int y, uint8_t sr, uint8_t sg, uint8_t sb, float sa) {
    if (x < 0 || x >= w || y < 0 || y >= h || sa <= 0.001f) return;
    sa = std::min(1.0f, sa);
    uint32_t& dst = pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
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

  void fillRoundedRect(float x, float y, float rw, float rh, float radius, ArgbColor fill, float alphaMul = 1.0f) {
    if (rw <= 0.0f || rh <= 0.0f) return;
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 2.0f)));
    const float fa = (static_cast<float>(fill.a) / 255.0f) * alphaMul;
    for (int py = y0; py <= y1; ++py) {
      for (int px = x0; px <= x1; ++px) {
        const float d = sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, fill.r, fill.g, fill.b, cov * fa);
      }
    }
  }

  void fillRoundedRectBorder(
      float x,
      float y,
      float rw,
      float rh,
      float radius,
      float borderW,
      ArgbColor fill,
      ArgbColor border,
      float alphaMul = 1.0f) {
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
      for (int px = x0; px <= x1; ++px) {
        const float d = sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float outerCov = clampf(0.5f - d, 0.0f, 1.0f);
        if (outerCov <= 0.001f) continue;
        const float innerCov = clampf(0.5f - (d + borderW), 0.0f, 1.0f);
        if (innerCov > 0.001f) blendPixel(px, py, fill.r, fill.g, fill.b, innerCov * fa);
        const float ringCov = std::max(0.0f, outerCov - innerCov);
        if (ringCov > 0.001f) blendPixel(px, py, border.r, border.g, border.b, ringCov * ba);
      }
    }
  }

  // Unified single-pass card + optional seamless bottom triangle tail + Gaussian drop shadow
  void drawFluentCard(
      float x,
      float y,
      float rw,
      float rh,
      float radius,
      float borderW,
      float spread,
      float tailX,
      float tailLen,
      ArgbColor fill,
      ArgbColor border,
      float alphaMul = 1.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const float hw = rw * 0.5f;
    const float hh = rh * 0.5f;
    const bool hasTail = tailLen > 0.5f;
    const float tipY = y + rh + tailLen;
    const float tailBaseW = std::max(12.0f, tailLen * 1.9f);
    const float tailRound = 1.6f;

    const float fa = (static_cast<float>(fill.a) / 255.0f) * alphaMul;
    const float ba = (static_cast<float>(border.a) / 255.0f) * alphaMul;
    const float sigma = std::max(2.0f, spread * 0.48f);
    const float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    const float shadowOffsetY = std::max(2.0f, spread * 0.24f);

    for (int py = 0; py < h; ++py) {
      const float fy = py + 0.5f;
      for (int px = 0; px < w; ++px) {
        const float fx = px + 0.5f;
        float d = sdRoundedBox(fx, fy, cx, cy, hw, hh, radius);
        if (hasTail) {
          const float dt = sdIsoscelesTriangleDown(fx, fy, tailX, tipY, tailBaseW, tailLen + 3.0f) - tailRound;
          d = std::min(d, dt);
        }

        // Soft Gaussian shadow shifted slightly downward
        if (d > -1.0f) {
          float ds = sdRoundedBox(fx, fy - shadowOffsetY, cx, cy, hw, hh, radius);
          if (hasTail) {
            const float dts = sdIsoscelesTriangleDown(fx, fy - shadowOffsetY, tailX, tipY, tailBaseW, tailLen + 3.0f) - tailRound;
            ds = std::min(ds, dts);
          }
          if (ds > 0.0f && ds < spread) {
            const float g = std::exp(-ds * ds * inv2s2);
            blendPixel(px, py, ui::kShadowR, ui::kShadowG, ui::kShadowB, g * 0.27f * alphaMul);
          }
        }

        const float outerCov = clampf(0.5f - d, 0.0f, 1.0f);
        if (outerCov <= 0.001f) continue;

        // Subtle warm parchment sheen matching Electron cream cards
        const float sheen = clampf(1.0f - (fy - y) / std::max(1.0f, rh), 0.0f, 1.0f);
        const uint8_t fr = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.r) + static_cast<int>(sheen * 2.0f)));
        const uint8_t fg = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.g) + static_cast<int>(sheen * 2.0f)));
        const uint8_t fb = static_cast<uint8_t>(std::min(255, static_cast<int>(fill.b) + static_cast<int>(sheen * 2.0f)));

        blendPixel(px, py, fr, fg, fb, outerCov * fa);
        const float innerCov = clampf(0.5f - (d + borderW), 0.0f, 1.0f);
        const float ringCov = std::max(0.0f, outerCov - innerCov);
        if (ringCov > 0.001f) {
          blendPixel(px, py, border.r, border.g, border.b, ringCov * ba);
        }
      }
    }
  }

  void drawLine(float x0, float y0, float x1, float y1, float thick, ArgbColor col, float alphaMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const float d = sdSegment(px + 0.5f, py + 0.5f, x0, y0, x1, y1) - halfT;
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawCircleFill(float cx, float cy, float r, ArgbColor col, float alphaMul = 1.0f) {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const float d = std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r;
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawCircleStroke(float cx, float cy, float r, float thick, ArgbColor col, float alphaMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - halfT - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(cx + r + halfT + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - halfT - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + r + halfT + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const float d = std::abs(std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r) - halfT;
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawRectStroke(float x, float y, float rw, float rh, float radius, float thick, ArgbColor col, float alphaMul = 1.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - thick - 2.0f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + thick + 2.0f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - thick - 2.0f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + thick + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    const float halfT = thick * 0.5f;
    for (int py = y0; py <= y1; ++py) {
      for (int px = x0; px <= x1; ++px) {
        const float d = std::abs(sdRoundedBox(px + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius)) - halfT;
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawCrescentFill(
      float cx,
      float cy,
      float rOuter,
      float offsetX,
      float offsetY,
      float rInner,
      ArgbColor col,
      float alphaMul = 1.0f) {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - rOuter - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(cx + rOuter + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - rOuter - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + rOuter + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    for (int py = minY; py <= maxY; ++py) {
      const float fy = py + 0.5f;
      for (int px = minX; px <= maxX; ++px) {
        const float fx = px + 0.5f;
        const float dOuter = std::hypot(fx - cx, fy - cy) - rOuter;
        const float dInner = std::hypot(fx - (cx + offsetX), fy - (cy + offsetY)) - rInner;
        const float d = std::max(dOuter, -dInner);
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawArcStroke(
      float cx,
      float cy,
      float r,
      float thick,
      float startRad,
      float sweepRad,
      ArgbColor col,
      float alphaMul = 1.0f) {
    constexpr float kTwoPi = 6.28318530718f;
    const float halfT = thick * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - halfT - 2.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(cx + r + halfT + 2.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - halfT - 2.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + r + halfT + 2.0f)));
    const float baseA = (static_cast<float>(col.a) / 255.0f) * alphaMul;
    const float ax = cx + r * std::cos(startRad);
    const float ay = cy + r * std::sin(startRad);
    const float bx = cx + r * std::cos(startRad + sweepRad);
    const float by = cy + r * std::sin(startRad + sweepRad);
    for (int py = minY; py <= maxY; ++py) {
      const float fy = py + 0.5f;
      for (int px = minX; px <= maxX; ++px) {
        const float fx = px + 0.5f;
        float rel = std::atan2(fy - cy, fx - cx) - startRad;
        while (rel < 0.0f) rel += kTwoPi;
        while (rel >= kTwoPi) rel -= kTwoPi;
        float d;
        if (rel <= sweepRad) {
          d = std::abs(std::hypot(fx - cx, fy - cy) - r) - halfT;
        } else {
          d = std::min(std::hypot(fx - ax, fy - ay), std::hypot(fx - bx, fy - by)) - halfT;
        }
        const float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col.r, col.g, col.b, cov * baseA);
      }
    }
  }

  void drawIcon(UiIcon icon, float cx, float cy, float size, ArgbColor overrideCol = {0, 0, 0, 0}, float alphaMul = 1.0f) {
    const float u = size * 0.5f;
    const float t = std::max(1.05f, size * 0.056f);
    const bool hasOv = overrideCol.a > 0;
    auto pick = [&](ArgbColor def) { return hasOv ? overrideCol : def; };

    switch (icon) {
      case UiIcon::Seed: {
        // Lucide-style Cookie icon with chocolate chips
        const ArgbColor c = pick(kColCookie);
        drawCrescentFill(cx, cy, u * 0.66f, u * 0.50f, -u * 0.44f, u * 0.32f, c, 0.14f * alphaMul);
        drawArcStroke(cx, cy, u * 0.66f, t, 0.12f, 4.70f, c, alphaMul);
        drawArcStroke(cx + u * 0.50f, cy - u * 0.44f, u * 0.34f, t * 0.92f, 1.65f, 1.45f, c, alphaMul);
        drawCircleFill(cx - u * 0.22f, cy - u * 0.20f, u * 0.11f, c, alphaMul);
        drawCircleFill(cx - u * 0.28f, cy + u * 0.22f, u * 0.10f, c, alphaMul);
        drawCircleFill(cx + u * 0.18f, cy + u * 0.28f, u * 0.11f, c, alphaMul);
        drawCircleFill(cx + u * 0.04f, cy - u * 0.02f, u * 0.09f, c, alphaMul);
        break;
      }
      case UiIcon::Ball: {
        // Lucide-style Sparkles icon matching Electron's rose-500 Ball quick action
        const ArgbColor c = pick(kColSparkle);
        drawCircleFill(cx, cy, u * 0.64f, c, 0.15f * alphaMul);
        drawCircleStroke(cx, cy, u * 0.64f, t, c, alphaMul);
        drawArcStroke(cx, cy, u * 0.42f, t * 0.8f, -2.55f, 1.35f, c, 0.85f * alphaMul);
        drawArcStroke(cx, cy, u * 0.42f, t * 0.8f, 0.60f, 1.35f, c, 0.85f * alphaMul);
        drawCircleFill(cx + u * 0.24f, cy - u * 0.24f, u * 0.10f, c, 0.85f * alphaMul);
        break;
      }
      case UiIcon::Kick: {
        const ArgbColor c = pick(kColKick);
        drawCircleFill(cx - u * 0.20f, cy + u * 0.16f, u * 0.44f, c, 0.16f * alphaMul);
        drawCircleStroke(cx - u * 0.20f, cy + u * 0.16f, u * 0.44f, t, c, alphaMul);
        drawLine(cx + u * 0.18f, cy - u * 0.18f, cx + u * 0.64f, cy - u * 0.64f, t, c, alphaMul);
        drawLine(cx + u * 0.34f, cy + u * 0.06f, cx + u * 0.72f, cy - u * 0.08f, t * 0.9f, c, alphaMul);
        drawLine(cx + u * 0.02f, cy - u * 0.36f, cx + u * 0.16f, cy - u * 0.72f, t * 0.9f, c, alphaMul);
        break;
      }
      case UiIcon::Zoomies: {
        // Clean Lucide Zap icon
        const ArgbColor c = pick(kColZoom);
        drawLine(cx + u * 0.12f, cy - u * 0.72f, cx - u * 0.46f, cy + u * 0.08f, t * 1.1f, c, alphaMul);
        drawLine(cx - u * 0.46f, cy + u * 0.08f, cx + u * 0.08f, cy + u * 0.08f, t * 1.1f, c, alphaMul);
        drawLine(cx + u * 0.08f, cy + u * 0.08f, cx - u * 0.12f, cy + u * 0.72f, t * 1.1f, c, alphaMul);
        drawLine(cx - u * 0.12f, cy + u * 0.72f, cx + u * 0.46f, cy - u * 0.08f, t * 1.1f, c, alphaMul);
        drawLine(cx + u * 0.46f, cy - u * 0.08f, cx - u * 0.08f, cy - u * 0.08f, t * 1.1f, c, alphaMul);
        drawLine(cx - u * 0.08f, cy - u * 0.08f, cx + u * 0.12f, cy - u * 0.72f, t * 1.0f, c, alphaMul);
        break;
      }
      case UiIcon::Nap: {
        // Exact SDF crescent Moon (no background cutout hole!) + tiny star
        const ArgbColor c = pick(kColMoon);
        drawCrescentFill(cx - u * 0.06f, cy + u * 0.04f, u * 0.62f, u * 0.34f, -u * 0.28f, u * 0.52f, c, alphaMul);
        drawLine(cx + u * 0.46f, cy - u * 0.46f, cx + u * 0.68f, cy - u * 0.46f, t * 0.72f, c, 0.85f * alphaMul);
        drawLine(cx + u * 0.57f, cy - u * 0.57f, cx + u * 0.57f, cy - u * 0.35f, t * 0.72f, c, 0.85f * alphaMul);
        break;
      }
      case UiIcon::Wake: {
        const ArgbColor c = pick(kColSun);
        drawCircleFill(cx, cy, u * 0.32f, c, 0.20f * alphaMul);
        drawCircleStroke(cx, cy, u * 0.32f, t, c, alphaMul);
        for (int i = 0; i < 8; ++i) {
          const float a = i * 0.785398f;
          drawLine(cx + std::cos(a) * u * 0.52f, cy + std::sin(a) * u * 0.52f,
                   cx + std::cos(a) * u * 0.74f, cy + std::sin(a) * u * 0.74f, t * 0.9f, c, alphaMul);
        }
        break;
      }
      case UiIcon::Hide: {
        const ArgbColor c = pick(kColHide);
        drawLine(cx - u * 0.64f, cy, cx + u * 0.44f, cy, t, c, alphaMul);
        drawLine(cx + u * 0.06f, cy - u * 0.38f, cx + u * 0.46f, cy, t, c, alphaMul);
        drawLine(cx + u * 0.06f, cy + u * 0.38f, cx + u * 0.46f, cy, t, c, alphaMul);
        drawLine(cx + u * 0.70f, cy - u * 0.56f, cx + u * 0.70f, cy + u * 0.56f, t, c, alphaMul);
        break;
      }
      case UiIcon::Folder: {
        // Lucide-style outlined FolderOpen in sky-700
        const ArgbColor c = pick(kColFolder);
        fillRoundedRect(cx - u * 0.70f, cy - u * 0.34f, u * 1.40f, u * 0.92f, u * 0.16f, c, 0.14f * alphaMul);
        drawLine(cx - u * 0.70f, cy + u * 0.46f, cx - u * 0.70f, cy - u * 0.46f, t, c, alphaMul);
        drawLine(cx - u * 0.70f, cy - u * 0.46f, cx - u * 0.18f, cy - u * 0.46f, t, c, alphaMul);
        drawLine(cx - u * 0.18f, cy - u * 0.46f, cx - u * 0.02f, cy - u * 0.24f, t, c, alphaMul);
        drawLine(cx - u * 0.02f, cy - u * 0.24f, cx + u * 0.54f, cy - u * 0.24f, t, c, alphaMul);
        drawLine(cx + u * 0.54f, cy - u * 0.24f, cx + u * 0.54f, cy - u * 0.04f, t, c, alphaMul);
        drawLine(cx - u * 0.70f, cy + u * 0.46f, cx - u * 0.46f, cy - u * 0.02f, t, c, alphaMul);
        drawLine(cx - u * 0.46f, cy - u * 0.02f, cx + u * 0.72f, cy - u * 0.02f, t, c, alphaMul);
        drawLine(cx + u * 0.72f, cy - u * 0.02f, cx + u * 0.48f, cy + u * 0.50f, t, c, alphaMul);
        drawLine(cx - u * 0.70f, cy + u * 0.50f, cx + u * 0.48f, cy + u * 0.50f, t, c, alphaMul);
        break;
      }
      case UiIcon::House: {
        // Lucide Home icon in amber-700
        const ArgbColor c = pick(kColHouse);
        fillRoundedRect(cx - u * 0.48f, cy - u * 0.04f, u * 0.96f, u * 0.64f, u * 0.08f, c, 0.12f * alphaMul);
        drawLine(cx - u * 0.70f, cy + u * 0.02f, cx, cy - u * 0.62f, t * 1.1f, c, alphaMul);
        drawLine(cx + u * 0.70f, cy + u * 0.02f, cx, cy - u * 0.62f, t * 1.1f, c, alphaMul);
        drawLine(cx - u * 0.50f, cy - u * 0.08f, cx - u * 0.50f, cy + u * 0.58f, t, c, alphaMul);
        drawLine(cx + u * 0.50f, cy - u * 0.08f, cx + u * 0.50f, cy + u * 0.58f, t, c, alphaMul);
        drawLine(cx - u * 0.50f, cy + u * 0.58f, cx + u * 0.50f, cy + u * 0.58f, t, c, alphaMul);
        drawRectStroke(cx - u * 0.16f, cy + u * 0.18f, u * 0.32f, u * 0.40f, u * 0.06f, t * 0.9f, c, alphaMul);
        break;
      }
      case UiIcon::Upright: {
        const ArgbColor c = pick(kColEmerald);
        drawCircleFill(cx, cy, u * 0.46f, c, 0.14f * alphaMul);
        drawLine(cx, cy - u * 0.66f, cx - u * 0.54f, cy - u * 0.38f, t, c, alphaMul);
        drawLine(cx, cy - u * 0.66f, cx + u * 0.54f, cy - u * 0.38f, t, c, alphaMul);
        drawLine(cx - u * 0.54f, cy - u * 0.38f, cx - u * 0.42f, cy + u * 0.22f, t, c, alphaMul);
        drawLine(cx + u * 0.54f, cy - u * 0.38f, cx + u * 0.42f, cy + u * 0.22f, t, c, alphaMul);
        drawLine(cx - u * 0.42f, cy + u * 0.22f, cx, cy + u * 0.68f, t, c, alphaMul);
        drawLine(cx + u * 0.42f, cy + u * 0.22f, cx, cy + u * 0.68f, t, c, alphaMul);
        drawLine(cx - u * 0.22f, cy + u * 0.02f, cx - u * 0.04f, cy + u * 0.22f, t * 0.95f, c, alphaMul);
        drawLine(cx - u * 0.04f, cy + u * 0.22f, cx + u * 0.28f, cy - u * 0.16f, t * 0.95f, c, alphaMul);
        break;
      }
      case UiIcon::Reset: {
        // Exact open-arc Lucide RotateCw/Ccw (no background cutout hole!)
        const ArgbColor c = pick(kColReset);
        drawArcStroke(cx, cy, u * 0.56f, t, -0.35f, 4.78f, c, alphaMul);
        drawLine(cx + u * 0.24f, cy - u * 0.56f, cx + u * 0.58f, cy - u * 0.52f, t, c, alphaMul);
        drawLine(cx + u * 0.58f, cy - u * 0.52f, cx + u * 0.54f, cy - u * 0.16f, t, c, alphaMul);
        break;
      }
      case UiIcon::Clock: {
        // Lucide Clock in amber-700
        const ArgbColor c = pick(kColClock);
        drawCircleFill(cx, cy, u * 0.62f, c, 0.12f * alphaMul);
        drawCircleStroke(cx, cy, u * 0.62f, t, c, alphaMul);
        drawLine(cx, cy, cx, cy - u * 0.36f, t, c, alphaMul);
        drawLine(cx, cy, cx + u * 0.26f, cy + u * 0.14f, t, c, alphaMul);
        break;
      }
      case UiIcon::Bell: {
        // Lucide Bell in amber-700
        const ArgbColor c = pick(kColClock);
        drawCircleFill(cx, cy - u * 0.06f, u * 0.44f, c, 0.12f * alphaMul);
        drawArcStroke(cx, cy - u * 0.12f, u * 0.42f, t, 3.1415926f, 6.2831852f, c, alphaMul);
        drawLine(cx - u * 0.42f, cy - u * 0.12f, cx - u * 0.56f, cy + u * 0.36f, t, c, alphaMul);
        drawLine(cx + u * 0.42f, cy - u * 0.12f, cx + u * 0.56f, cy + u * 0.36f, t, c, alphaMul);
        drawLine(cx - u * 0.62f, cy + u * 0.36f, cx + u * 0.62f, cy + u * 0.36f, t, c, alphaMul);
        drawLine(cx, cy - u * 0.66f, cx, cy - u * 0.54f, t, c, alphaMul);
        drawCircleFill(cx, cy + u * 0.56f, u * 0.13f, c, alphaMul);
        break;
      }
      case UiIcon::More: {
        // Lucide-style crisp horizontal ellipsis matching amber outline weight
        const ArgbColor c = pick(kColClock);
        const float r = std::max(1.35f, u * 0.16f);
        drawCircleFill(cx - u * 0.48f, cy, r, c, alphaMul);
        drawCircleFill(cx, cy, r, c, alphaMul);
        drawCircleFill(cx + u * 0.48f, cy, r, c, alphaMul);
        break;
      }
      case UiIcon::Back: {
        // Lucide ArrowLeft
        const ArgbColor c = pick(kColClock);
        drawLine(cx + u * 0.56f, cy, cx - u * 0.52f, cy, t, c, alphaMul);
        drawLine(cx - u * 0.06f, cy - u * 0.44f, cx - u * 0.54f, cy, t, c, alphaMul);
        drawLine(cx - u * 0.06f, cy + u * 0.44f, cx - u * 0.54f, cy, t, c, alphaMul);
        break;
      }
      case UiIcon::OpenExternal: {
        const ArgbColor c = pick(kColFolder);
        drawRectStroke(cx - u * 0.60f, cy - u * 0.34f, u * 0.94f, u * 0.94f, u * 0.14f, t, c, alphaMul);
        drawLine(cx - u * 0.02f, cy + u * 0.02f, cx + u * 0.60f, cy - u * 0.60f, t, c, alphaMul);
        drawLine(cx + u * 0.14f, cy - u * 0.60f, cx + u * 0.60f, cy - u * 0.60f, t, c, alphaMul);
        drawLine(cx + u * 0.60f, cy - u * 0.60f, cx + u * 0.60f, cy - u * 0.14f, t, c, alphaMul);
        break;
      }
      case UiIcon::Reveal: {
        const ArgbColor c = pick(kColClock);
        drawCircleStroke(cx - u * 0.16f, cy - u * 0.16f, u * 0.44f, t, c, alphaMul);
        drawLine(cx + u * 0.16f, cy + u * 0.16f, cx + u * 0.62f, cy + u * 0.62f, t * 1.15f, c, alphaMul);
        break;
      }
      case UiIcon::Trash: {
        const ArgbColor c = pick(kColQuit);
        drawLine(cx - u * 0.62f, cy - u * 0.40f, cx + u * 0.62f, cy - u * 0.40f, t, c, alphaMul);
        drawLine(cx - u * 0.24f, cy - u * 0.60f, cx + u * 0.24f, cy - u * 0.60f, t, c, alphaMul);
        drawRectStroke(cx - u * 0.44f, cy - u * 0.38f, u * 0.88f, u * 1.02f, u * 0.10f, t, c, alphaMul);
        drawLine(cx - u * 0.16f, cy - u * 0.12f, cx - u * 0.16f, cy + u * 0.38f, t * 0.8f, c, alphaMul);
        drawLine(cx + u * 0.16f, cy - u * 0.12f, cx + u * 0.16f, cy + u * 0.38f, t * 0.8f, c, alphaMul);
        break;
      }
      case UiIcon::Close: {
        const ArgbColor c = pick(kInkMuted);
        drawLine(cx - u * 0.46f, cy - u * 0.46f, cx + u * 0.46f, cy + u * 0.46f, t * 0.95f, c, alphaMul);
        drawLine(cx + u * 0.46f, cy - u * 0.46f, cx - u * 0.46f, cy + u * 0.46f, t * 0.95f, c, alphaMul);
        break;
      }
      case UiIcon::Check: {
        const ArgbColor c = pick(kColEmerald);
        drawLine(cx - u * 0.50f, cy + u * 0.02f, cx - u * 0.12f, cy + u * 0.42f, t * 1.15f, c, alphaMul);
        drawLine(cx - u * 0.12f, cy + u * 0.42f, cx + u * 0.56f, cy - u * 0.38f, t * 1.15f, c, alphaMul);
        break;
      }
      case UiIcon::Quit: {
        // Exact open-arc Lucide Power icon (no background cutout hole!)
        const ArgbColor c = pick(kColQuit);
        drawArcStroke(cx, cy + u * 0.06f, u * 0.54f, t, -0.96f, 5.06f, c, alphaMul);
        drawLine(cx, cy - u * 0.64f, cx, cy - u * 0.04f, t * 1.05f, c, alphaMul);
        break;
      }
      case UiIcon::Shield: {
        // Lucide ShieldCheck in amber-700 with soft tint
        const ArgbColor c = pick(kColShield);
        drawCircleFill(cx, cy, u * 0.46f, c, 0.14f * alphaMul);
        drawLine(cx, cy - u * 0.68f, cx + u * 0.56f, cy - u * 0.42f, t, c, alphaMul);
        drawLine(cx, cy - u * 0.68f, cx - u * 0.56f, cy - u * 0.42f, t, c, alphaMul);
        drawLine(cx - u * 0.56f, cy - u * 0.42f, cx - u * 0.48f, cy + u * 0.16f, t, c, alphaMul);
        drawLine(cx + u * 0.56f, cy - u * 0.42f, cx + u * 0.48f, cy + u * 0.16f, t, c, alphaMul);
        drawLine(cx - u * 0.48f, cy + u * 0.16f, cx, cy + u * 0.68f, t, c, alphaMul);
        drawLine(cx + u * 0.48f, cy + u * 0.16f, cx, cy + u * 0.68f, t, c, alphaMul);
        drawLine(cx - u * 0.22f, cy + u * 0.02f, cx - u * 0.04f, cy + u * 0.20f, t, c, alphaMul);
        drawLine(cx - u * 0.04f, cy + u * 0.20f, cx + u * 0.26f, cy - u * 0.16f, t, c, alphaMul);
        break;
      }
      case UiIcon::Warning: {
        const ArgbColor c = pick(kColQuit);
        drawLine(cx, cy - u * 0.66f, cx - u * 0.68f, cy + u * 0.56f, t * 1.1f, c, alphaMul);
        drawLine(cx, cy - u * 0.66f, cx + u * 0.68f, cy + u * 0.56f, t * 1.1f, c, alphaMul);
        drawLine(cx - u * 0.68f, cy + u * 0.56f, cx + u * 0.68f, cy + u * 0.56f, t * 1.1f, c, alphaMul);
        drawLine(cx, cy - u * 0.22f, cx, cy + u * 0.16f, t, c, alphaMul);
        drawCircleFill(cx, cy + u * 0.36f, t * 0.65f, c, alphaMul);
        break;
      }
      case UiIcon::Power: {
        // Lucide Power icon (open top arc + vertical stem)
        const ArgbColor c = pick(kAmberInk);
        drawArcStroke(cx, cy + u * 0.04f, u * 0.54f, t, -1.00f, 4.14f, c, alphaMul);
        drawLine(cx, cy - u * 0.62f, cx, cy - u * 0.04f, t, c, alphaMul);
        break;
      }
      case UiIcon::FileDoc:
      case UiIcon::FileImg:
      case UiIcon::FileCode:
      case UiIcon::FileZip:
      case UiIcon::FilePdf:
      case UiIcon::FileXls:
      case UiIcon::FileVid:
      case UiIcon::FileAud:
      case UiIcon::FileGeneric: {
        ArgbColor c = kColFileGeneric;
        if (icon == UiIcon::FileImg) c = kColFileImg;
        else if (icon == UiIcon::FileCode) c = kColFileCode;
        else if (icon == UiIcon::FileZip) c = kColFileZip;
        else if (icon == UiIcon::FilePdf) c = kColFileDoc;
        else if (icon == UiIcon::FileXls) c = kColFileXls;
        else if (icon == UiIcon::FileVid) c = kColFileVid;
        else if (icon == UiIcon::FileAud) c = kColFileAud;
        else if (icon == UiIcon::FileDoc) c = kColFileDoc;
        c = pick(c);

        fillRoundedRect(cx - u * 0.56f, cy - u * 0.68f, u * 1.12f, u * 1.36f, u * 0.16f, c, 0.15f * alphaMul);
        drawRectStroke(cx - u * 0.56f, cy - u * 0.68f, u * 1.12f, u * 1.36f, u * 0.16f, t * 0.9f, c, alphaMul);
        if (icon == UiIcon::FileImg) {
          drawCircleFill(cx - u * 0.22f, cy - u * 0.28f, u * 0.13f, c, alphaMul);
          drawLine(cx - u * 0.38f, cy + u * 0.38f, cx - u * 0.04f, cy + u * 0.02f, t * 0.9f, c, alphaMul);
          drawLine(cx - u * 0.04f, cy + u * 0.02f, cx + u * 0.18f, cy + u * 0.24f, t * 0.9f, c, alphaMul);
          drawLine(cx + u * 0.18f, cy + u * 0.24f, cx + u * 0.38f, cy + u * 0.04f, t * 0.9f, c, alphaMul);
        } else if (icon == UiIcon::FileCode) {
          drawLine(cx - u * 0.18f, cy - u * 0.22f, cx - u * 0.36f, cy, t * 0.9f, c, alphaMul);
          drawLine(cx - u * 0.36f, cy, cx - u * 0.18f, cy + u * 0.22f, t * 0.9f, c, alphaMul);
          drawLine(cx + u * 0.18f, cy - u * 0.22f, cx + u * 0.36f, cy, t * 0.9f, c, alphaMul);
          drawLine(cx + u * 0.36f, cy, cx + u * 0.18f, cy + u * 0.22f, t * 0.9f, c, alphaMul);
        } else if (icon == UiIcon::FileVid) {
          drawLine(cx - u * 0.18f, cy - u * 0.28f, cx + u * 0.26f, cy, t, c, alphaMul);
          drawLine(cx + u * 0.26f, cy, cx - u * 0.18f, cy + u * 0.28f, t, c, alphaMul);
          drawLine(cx - u * 0.18f, cy - u * 0.28f, cx - u * 0.18f, cy + u * 0.28f, t, c, alphaMul);
        } else if (icon == UiIcon::FileAud) {
          drawLine(cx - u * 0.28f, cy - u * 0.12f, cx - u * 0.28f, cy + u * 0.14f, t, c, alphaMul);
          drawLine(cx, cy - u * 0.30f, cx, cy + u * 0.30f, t, c, alphaMul);
          drawLine(cx + u * 0.28f, cy - u * 0.18f, cx + u * 0.28f, cy + u * 0.18f, t, c, alphaMul);
        } else if (icon == UiIcon::FileXls) {
          drawLine(cx - u * 0.34f, cy - u * 0.12f, cx + u * 0.34f, cy - u * 0.12f, t * 0.8f, c, alphaMul);
          drawLine(cx - u * 0.34f, cy + u * 0.20f, cx + u * 0.34f, cy + u * 0.20f, t * 0.8f, c, alphaMul);
          drawLine(cx, cy - u * 0.34f, cx, cy + u * 0.38f, t * 0.8f, c, alphaMul);
        } else {
          drawLine(cx - u * 0.30f, cy - u * 0.22f, cx + u * 0.30f, cy - u * 0.22f, t * 0.85f, c, alphaMul);
          drawLine(cx - u * 0.30f, cy + u * 0.06f, cx + u * 0.30f, cy + u * 0.06f, t * 0.85f, c, alphaMul);
          drawLine(cx - u * 0.30f, cy + u * 0.34f, cx + u * 0.12f, cy + u * 0.34f, t * 0.85f, c, alphaMul);
        }
        break;
      }
      case UiIcon::None:
      default:
        break;
    }
  }

  // 2x supersampled grayscale anti-aliased text (razor sharp on dark acrylic, zero ClearType halos!)
  void drawTextSS(
      const std::wstring& text,
      const RECT& rc,
      int fontPxHeight,
      int fontWeight,
      ArgbColor color,
      UINT format,
      float alphaMul = 1.0f) {
    if (text.empty()) return;
    const int rw = rc.right - rc.left;
    const int rh = rc.bottom - rc.top;
    if (rw <= 0 || rh <= 0) return;

    const int sw = rw * 2;
    const int sh = rh * 2;
    DibCanvas mask(sw, sh);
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

    const float baseA = (static_cast<float>(color.a) / 255.0f) * alphaMul;
    for (int y = 0; y < rh; ++y) {
      const int dy = rc.top + y;
      if (dy < 0 || dy >= h) continue;
      const size_t row0 = static_cast<size_t>(y * 2) * static_cast<size_t>(sw);
      const size_t row1 = row0 + static_cast<size_t>(sw);
      for (int x = 0; x < rw; ++x) {
        const int dx = rc.left + x;
        if (dx < 0 || dx >= w) continue;
        const size_t ox = static_cast<size_t>(x * 2);
        const uint32_t g00 = (mask.pixels[row0 + ox] >> 8) & 0xFFu;
        const uint32_t g10 = (mask.pixels[row0 + ox + 1u] >> 8) & 0xFFu;
        const uint32_t g01 = (mask.pixels[row1 + ox] >> 8) & 0xFFu;
        const uint32_t g11 = (mask.pixels[row1 + ox + 1u] >> 8) & 0xFFu;
        const uint32_t avg = (g00 + g10 + g01 + g11) >> 2;
        if (avg > 2u) {
          const float cov = static_cast<float>(avg) / 255.0f;
          blendPixel(dx, dy, color.r, color.g, color.b, cov * baseA);
        }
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

UiIcon categoryToIcon(FileDrawerCategory cat) {
  switch (cat) {
    case FileDrawerCategory::Image: return UiIcon::FileImg;
    case FileDrawerCategory::Code: return UiIcon::FileCode;
    case FileDrawerCategory::Archive: return UiIcon::FileZip;
    case FileDrawerCategory::Spreadsheet: return UiIcon::FileXls;
    case FileDrawerCategory::Video: return UiIcon::FileVid;
    case FileDrawerCategory::Audio: return UiIcon::FileAud;
    case FileDrawerCategory::Pdf: return UiIcon::FilePdf;
    case FileDrawerCategory::Document: return UiIcon::FileDoc;
    case FileDrawerCategory::File:
    default: return UiIcon::FileGeneric;
  }
}

std::wstring widenAscii(const std::string& s) {
  std::wstring out;
  out.reserve(s.size());
  for (unsigned char ch : s) {
    out.push_back(static_cast<wchar_t>(ch));
  }
  return out;
}

ArgbColor bubbleDotColor(const std::wstring& text) {
  if (text.find(L"Already") != std::wstring::npos || text.find(L"Removed") != std::wstring::npos) {
    return kColCookie;
  }
  if (text.find(L"Couldn't") != std::wstring::npos || text.find(L"full") != std::wstring::npos) {
    return kColQuit;
  }
  return kColEmerald;
}

} // namespace

// --- ModernMenuWindow ---

ModernMenuWindow::~ModernMenuWindow() {
  destroy();
}

bool ModernMenuWindow::create(HINSTANCE hInstance, HWND ownerHwnd) {
  if (hwnd_) return true;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = ModernMenuWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kModernMenuClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kModernMenuClass,
      L"",
      WS_POPUP,
      0,
      0,
      260,
      200,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void ModernMenuWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
  hits_.clear();
}

void ModernMenuWindow::showAt(
    int screenX,
    int screenY,
    const RECT& workArea,
    float dpiScale,
    ModernMenuSpec spec,
    std::function<void(UINT)> onCommand,
    std::function<void()> onClosed) {
  if (!hwnd_) return;
  hasAnchor_ = false;
  spec_ = std::move(spec);
  onCommand_ = std::move(onCommand);
  onClosed_ = std::move(onClosed);
  dpiScale_ = std::max(1.0f, dpiScale);
  hoveredHit_ = -1;
  executingCmd_ = false;
  open_ = true;

  computeLayout(screenX, screenY, workArea);
  render();
  openedAt_ = std::chrono::steady_clock::now();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
}

void ModernMenuWindow::showAnchored(
    const ui::PanelAnchor& anchor,
    ModernMenuSpec spec,
    std::function<void(UINT)> onCommand,
    std::function<void()> onClosed) {
  if (!hwnd_) return;
  hasAnchor_ = true;
  anchor_ = anchor;
  spec_ = std::move(spec);
  onCommand_ = std::move(onCommand);
  onClosed_ = std::move(onClosed);
  dpiScale_ = std::max(1.0f, anchor.dpiScale);
  hoveredHit_ = -1;
  executingCmd_ = false;
  open_ = true;

  const RECT wa{anchor.workLeft, anchor.workTop, anchor.workRight, anchor.workBottom};
  computeLayout(anchor.ponponCenterX, anchor.ponponTopY, wa);
  render();
  openedAt_ = std::chrono::steady_clock::now();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
}

void ModernMenuWindow::replaceSpec(ModernMenuSpec spec) {
  if (!hwnd_ || !open_) return;
  spec_ = std::move(spec);
  hoveredHit_ = -1;
  const RECT wa{anchor_.workLeft, anchor_.workTop, anchor_.workRight, anchor_.workBottom};
  computeLayout(posX_ + cardX_, posY_ + cardY_, wa);
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE);
  render();
}

void ModernMenuWindow::close() {
  if (!open_) return;
  open_ = false;
  hoveredHit_ = -1;
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
  auto cb = std::move(onClosed_);
  onClosed_ = {};
  onCommand_ = {};
  if (cb) cb();
}

void ModernMenuWindow::computeLayout(int screenX, int screenY, const RECT& workArea) {
  hits_.clear();
  const float s = dpiScale_;
  const int shadowPad = static_cast<int>(std::lround(14.0f * s));
  const int padX = static_cast<int>(std::lround(6.0f * s));
  const int padY = static_cast<int>(std::lround(6.0f * s));

  int desiredW = static_cast<int>(std::lround(static_cast<float>(spec_.minWidthPx) * s));
  if (!spec_.quickActions.empty()) {
    const int minQuickW = static_cast<int>(spec_.quickActions.size()) * static_cast<int>(std::lround(52.0f * s)) + padX * 2;
    desiredW = std::max(desiredW, minQuickW);
  }

  // Measure widest row text using the unified body font size
  const int menuFontPx = ui::fontBody(s);
  HDC screen = GetDC(nullptr);
  HFONT f = createUiFont(menuFontPx, FW_NORMAL);
  HFONT oldF = (screen && f) ? static_cast<HFONT>(SelectObject(screen, f)) : nullptr;
  for (const auto& item : spec_.items) {
    if (item.kind == ModernMenuItemKind::Action && screen) {
      RECT rc{0, 0, 500, 40};
      DrawTextW(screen, item.label.c_str(), static_cast<int>(item.label.size()), &rc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
      int rowNeed = static_cast<int>(rc.right - rc.left) + static_cast<int>(std::lround(78.0f * s));
      if (!item.hint.empty()) {
        RECT hrc{0, 0, 200, 40};
        DrawTextW(screen, item.hint.c_str(), static_cast<int>(item.hint.size()), &hrc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        rowNeed += static_cast<int>(hrc.right - hrc.left) + static_cast<int>(std::lround(18.0f * s));
      }
      desiredW = std::max(desiredW, rowNeed);
    }
  }
  if (oldF) SelectObject(screen, oldF);
  if (f) DeleteObject(f);
  if (screen) ReleaseDC(nullptr, screen);

  cardW_ = std::clamp(desiredW, static_cast<int>(std::lround(216.0f * s)), static_cast<int>(std::lround(330.0f * s)));
  cardX_ = shadowPad;
  cardY_ = shadowPad;

  int curY = cardY_ + padY;

  // Quick-action bar (matches Windows 11 Cut | Copy | Rename | Share | Delete strip)
  if (!spec_.quickActions.empty()) {
    const int n = static_cast<int>(spec_.quickActions.size());
    const int barH = static_cast<int>(std::lround(58.0f * s));
    const int availW = cardW_ - padX * 2;
    const int tileW = availW / n;
    for (int i = 0; i < n; ++i) {
      const int tx0 = cardX_ + padX + i * tileW;
      const int tx1 = (i == n - 1) ? (cardX_ + cardW_ - padX) : (tx0 + tileW);
      HitRect hr{};
      hr.rc = RECT{tx0 + 2, curY + 2, tx1 - 2, curY + barH - 2};
      hr.cmdId = spec_.quickActions[static_cast<size_t>(i)].cmdId;
      hr.disabled = spec_.quickActions[static_cast<size_t>(i)].disabled;
      hr.isQuick = true;
      hr.subIndex = i;
      hits_.push_back(hr);
    }
    curY += barH;
    // Separator right under quick bar
    curY += static_cast<int>(std::lround(9.0f * s));
  }

  for (size_t i = 0; i < spec_.items.size(); ++i) {
    const auto& it = spec_.items[i];
    if (it.kind == ModernMenuItemKind::Separator) {
      curY += static_cast<int>(std::lround(9.0f * s));
    } else if (it.kind == ModernMenuItemKind::Action) {
      const int rh = static_cast<int>(std::lround(36.0f * s));
      HitRect hr{};
      hr.rc = RECT{cardX_ + padX, curY, cardX_ + cardW_ - padX, curY + rh};
      hr.cmdId = it.cmdId;
      hr.disabled = it.disabled;
      hr.keepOpen = it.keepOpen;
      hr.itemIndex = static_cast<int>(i);
      hits_.push_back(hr);
      curY += rh + static_cast<int>(std::lround(2.0f * s));
    } else if (it.kind == ModernMenuItemKind::ScaleRow) {
      const int rh = static_cast<int>(std::lround(36.0f * s));
      const int n = static_cast<int>(it.scaleOptions.size());
      if (n > 0) {
        const int labelW = static_cast<int>(std::lround(58.0f * s));
        const int pillsX0 = cardX_ + padX + labelW;
        const int avail = std::max(40, (cardX_ + cardW_ - padX) - pillsX0);
        const int gap = static_cast<int>(std::lround(4.0f * s));
        const int pillW = (avail - gap * (n - 1)) / n;
        for (int k = 0; k < n; ++k) {
          const int px0 = pillsX0 + k * (pillW + gap);
          const int px1 = (k == n - 1) ? (cardX_ + cardW_ - padX) : (px0 + pillW);
          HitRect hr{};
          hr.rc = RECT{px0, curY + 3, px1, curY + rh - 3};
          hr.cmdId = it.scaleOptions[static_cast<size_t>(k)].cmdId;
          hr.isScale = true;
          hr.itemIndex = static_cast<int>(i);
          hr.subIndex = k;
          hits_.push_back(hr);
        }
      }
      curY += rh + static_cast<int>(std::lround(2.0f * s));
    } else if (it.kind == ModernMenuItemKind::InfoFooter) {
      curY += static_cast<int>(std::lround(28.0f * s));
    }
  }

  curY += padY;
  cardH_ = curY - cardY_;
  winW_ = cardW_ + shadowPad * 2;
  winH_ = cardH_ + shadowPad * 2;

  if (hasAnchor_) {
    const ui::PanelPos pos = ui::computeAbovePonponRect(anchor_, cardX_, cardY_, cardW_, cardH_);
    posX_ = pos.x;
    posY_ = pos.y;
  } else {
    // Smart positioning: prefer below-right, flip upward when near bottom/taskbar
    int px = screenX - shadowPad;
    int py = screenY - shadowPad;
    if (px + winW_ > workArea.right - 4) {
      px = screenX - winW_ + shadowPad;
    }
    if (py + winH_ > workArea.bottom - 4) {
      py = screenY - winH_ + shadowPad;
    }
    px = std::clamp<int>(px, workArea.left + 2, std::max<int>(workArea.left + 2, workArea.right - winW_ - 2));
    py = std::clamp<int>(py, workArea.top + 2, std::max<int>(workArea.top + 2, workArea.bottom - winH_ - 2));
    posX_ = px;
    posY_ = py;
  }
}

int ModernMenuWindow::hitTest(int x, int y) const {
  for (size_t i = 0; i < hits_.size(); ++i) {
    const RECT& r = hits_[i].rc;
    if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void ModernMenuWindow::render() {
  if (!hwnd_) return;
  DibCanvas c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const int menuFontPx = ui::fontBody(s);
  const int menuSmallPx = ui::fontSmall(s);
  const int menuCaptionPx = ui::fontCaption(s);
  const float padX = 6.0f * s;
  const int iPadY = static_cast<int>(std::lround(6.0f * s));

  c.drawFluentCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      12.0f * s,
      std::max(1.0f, 1.0f * s),
      13.0f * s,
      0.0f,
      0.0f,
      kSurface,
      kBorderRim);

  int curY = cardY_ + iPadY;

  // Quick-action bar with warm Electron header tint
  if (!spec_.quickActions.empty()) {
    const int n = static_cast<int>(spec_.quickActions.size());
    const int barH = static_cast<int>(std::lround(58.0f * s));
    const int availW = cardW_ - static_cast<int>(std::lround(padX * 2.0f));
    const int tileW = availW / n;

    c.fillRoundedRect(
        static_cast<float>(cardX_ + 2),
        static_cast<float>(cardY_ + 2),
        static_cast<float>(cardW_ - 4),
        static_cast<float>(iPadY + barH + 2),
        10.0f * s,
        kSurfaceHeader);

    for (size_t hi = 0; hi < hits_.size(); ++hi) {
      const HitRect& hr = hits_[hi];
      if (!hr.isQuick) continue;
      const auto& qa = spec_.quickActions[static_cast<size_t>(hr.subIndex)];
      const bool hov = (static_cast<int>(hi) == hoveredHit_) && !qa.disabled;
      if (hov || qa.active) {
        c.fillRoundedRect(
            static_cast<float>(hr.rc.left),
            static_cast<float>(hr.rc.top),
            static_cast<float>(hr.rc.right - hr.rc.left),
            static_cast<float>(hr.rc.bottom - hr.rc.top),
            7.0f * s,
            qa.active ? kSoftAmberFill : kHoverBg);
      }
      const float cx = (hr.rc.left + hr.rc.right) * 0.5f;
      const float iy = hr.rc.top + 19.0f * s;
      c.drawIcon(qa.icon, cx, iy, 22.5f * s, qa.disabled ? kInkDisabled : kAmberInk);
      RECT lrc{hr.rc.left, static_cast<LONG>(std::lround(hr.rc.top + 32.0f * s)), hr.rc.right, hr.rc.bottom - 2};
      c.drawTextSS(
          qa.label,
          lrc,
          menuSmallPx,
          qa.active ? FW_SEMIBOLD : FW_NORMAL,
          qa.disabled ? kInkDisabled : kInkPrimary,
          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // Vertical hairline dividers between quick actions
    for (int i = 1; i < n; ++i) {
      const float lx = static_cast<float>(cardX_ + static_cast<int>(std::lround(padX)) + i * tileW);
      c.fillRoundedRect(lx, static_cast<float>(curY + 12.0f * s), 1.0f, barH - 24.0f * s, 0.5f, kDivider);
    }

    curY += barH;
    // Horizontal divider under quick bar
    c.fillRoundedRect(
        static_cast<float>(cardX_ + 2),
        static_cast<float>(curY + 4.0f * s),
        static_cast<float>(cardW_ - 4),
        1.0f,
        0.5f,
        kDivider);
    curY += static_cast<int>(std::lround(9.0f * s));
  }

  for (size_t i = 0; i < spec_.items.size(); ++i) {
    const auto& it = spec_.items[i];
    if (it.kind == ModernMenuItemKind::Separator) {
      c.fillRoundedRect(
          static_cast<float>(cardX_ + 2),
          static_cast<float>(curY + 4.0f * s),
          static_cast<float>(cardW_ - 4),
          1.0f,
          0.5f,
          kDivider);
      curY += static_cast<int>(std::lround(9.0f * s));
    } else if (it.kind == ModernMenuItemKind::Action) {
      const int rh = static_cast<int>(std::lround(36.0f * s));
      bool hov = false;
      for (size_t hi = 0; hi < hits_.size(); ++hi) {
        if (!hits_[hi].isQuick && !hits_[hi].isScale && hits_[hi].itemIndex == static_cast<int>(i)) {
          hov = (static_cast<int>(hi) == hoveredHit_) && !it.disabled;
          if (hov) {
            c.fillRoundedRect(
                static_cast<float>(hits_[hi].rc.left),
                static_cast<float>(hits_[hi].rc.top),
                static_cast<float>(hits_[hi].rc.right - hits_[hi].rc.left),
                static_cast<float>(hits_[hi].rc.bottom - hits_[hi].rc.top),
                6.0f * s,
                it.destructive ? kDangerHoverBg : kHoverBg);
          }
          break;
        }
      }

      const float iconCx = cardX_ + padX + 18.0f * s;
      const float iconCy = curY + rh * 0.5f;
      if (it.icon != UiIcon::None) {
        const ArgbColor iconCol = it.disabled
                                      ? kInkDisabled
                                      : (it.destructive
                                             ? (hov ? kDangerText : ArgbColor{0, 0, 0, 0})
                                             : kAmberInk);
        c.drawIcon(it.icon, iconCx, iconCy, 21.5f * s, iconCol);
      }

      const int tx0 = cardX_ + static_cast<int>(std::lround(padX + 38.0f * s));
      int tx1 = cardX_ + cardW_ - static_cast<int>(std::lround(padX + 10.0f * s));
      if (it.isToggle) {
        const float sw = 34.0f * s;
        const float sh = 18.0f * s;
        const float sx = static_cast<float>(tx1) - sw;
        const float sy = iconCy - sh * 0.5f;
        const ArgbColor trackCol = it.checked
                                       ? (hov ? ui::asColor<ArgbColor>(ui::kAmberHover) : kAmberInk)
                                       : (hov ? kSwitchOffHover : kSwitchOff);
        c.fillRoundedRect(sx, sy, sw, sh, sh * 0.5f, trackCol);
        const float kr = sh * 0.36f;
        const float kx = it.checked ? (sx + sw - sh * 0.5f) : (sx + sh * 0.5f);
        c.drawCircleFill(kx, iconCy, kr, kAccentText, 1.0f);
        tx1 -= static_cast<int>(std::lround(sw + 10.0f * s));
      } else if (it.checked) {
        c.drawIcon(UiIcon::Check, static_cast<float>(tx1 - 6), iconCy, 16.5f * s, kAmberInk);
        tx1 -= static_cast<int>(std::lround(20.0f * s));
      } else if (it.showChevron) {
        const float chx = static_cast<float>(tx1 - 5.0f * s);
        const float cw = 3.6f * s;
        const float ct = std::max(1.1f, 1.25f * s);
        c.drawLine(chx - cw * 0.55f, iconCy - cw, chx + cw * 0.55f, iconCy, ct, kInkMuted);
        c.drawLine(chx + cw * 0.55f, iconCy, chx - cw * 0.55f, iconCy + cw, ct, kInkMuted);
        tx1 -= static_cast<int>(std::lround(16.0f * s));
      } else if (!it.hint.empty()) {
        RECT hrc{tx0, curY, tx1, curY + rh};
        c.drawTextSS(
            it.hint,
            hrc,
            menuCaptionPx,
            FW_NORMAL,
            kInkMuted,
            DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        tx1 -= static_cast<int>(std::lround(54.0f * s));
      }

      RECT lrc{tx0, curY, tx1, curY + rh};
      c.drawTextSS(
          it.label,
          lrc,
          menuFontPx,
          FW_NORMAL,
          it.disabled ? kInkDisabled : (it.destructive && hov ? kDangerText : kInkPrimary),
          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      curY += rh + static_cast<int>(std::lround(2.0f * s));
    } else if (it.kind == ModernMenuItemKind::ScaleRow) {
      const int rh = static_cast<int>(std::lround(36.0f * s));
      RECT lrc{
          cardX_ + static_cast<int>(std::lround(padX + 10.0f * s)),
          curY,
          cardX_ + static_cast<int>(std::lround(padX + 58.0f * s)),
          curY + rh};
      c.drawTextSS(it.label, lrc, menuFontPx, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

      for (size_t hi = 0; hi < hits_.size(); ++hi) {
        const HitRect& hr = hits_[hi];
        if (!hr.isScale || hr.itemIndex != static_cast<int>(i)) continue;
        const auto& opt = it.scaleOptions[static_cast<size_t>(hr.subIndex)];
        const bool hov = (static_cast<int>(hi) == hoveredHit_);
        if (opt.selected) {
          c.fillRoundedRectBorder(
              static_cast<float>(hr.rc.left),
              static_cast<float>(hr.rc.top),
              static_cast<float>(hr.rc.right - hr.rc.left),
              static_cast<float>(hr.rc.bottom - hr.rc.top),
              6.0f * s,
              1.0f,
              kAccentFill,
              kAccentBorder);
        } else {
          c.fillRoundedRect(
              static_cast<float>(hr.rc.left),
              static_cast<float>(hr.rc.top),
              static_cast<float>(hr.rc.right - hr.rc.left),
              static_cast<float>(hr.rc.bottom - hr.rc.top),
              6.0f * s,
              hov ? kHoverStrongBg : kHoverBg);
        }
        c.drawTextSS(
            opt.label,
            hr.rc,
            menuSmallPx,
            opt.selected ? FW_SEMIBOLD : FW_NORMAL,
            opt.selected ? kAccentText : kInkPrimary,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      }
      curY += rh + static_cast<int>(std::lround(2.0f * s));
    } else if (it.kind == ModernMenuItemKind::InfoFooter) {
      const int rh = static_cast<int>(std::lround(28.0f * s));
      RECT frc{
          cardX_ + static_cast<int>(std::lround(padX + 10.0f * s)),
          curY,
          cardX_ + cardW_ - static_cast<int>(std::lround(padX + 10.0f * s)),
          curY + rh};
      c.drawTextSS(it.label, frc, menuCaptionPx, FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      curY += rh;
    }
  }

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK ModernMenuWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<ModernMenuWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<ModernMenuWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT ModernMenuWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam) == WA_INACTIVE && open_ && !executingCmd_) {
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
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit != hoveredHit_) {
        hoveredHit_ = hit;
        render();
      }
      return 0;
    }

    case WM_LBUTTONUP: {
      const int hit = hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit >= 0 && !hits_[static_cast<size_t>(hit)].disabled) {
        const UINT cmd = hits_[static_cast<size_t>(hit)].cmdId;
        const bool keepOpen = hits_[static_cast<size_t>(hit)].keepOpen;
        if (keepOpen) {
          auto onCmd = onCommand_;
          if (onCmd) onCmd(cmd);
        } else {
          auto onCmd = std::move(onCommand_);
          executingCmd_ = true;
          close();
          executingCmd_ = false;
          if (onCmd) onCmd(cmd);
        }
      } else {
        close();
      }
      return 0;
    }

    case WM_RBUTTONUP:
      close();
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// --- SpeechBubbleWindow ---

SpeechBubbleWindow::~SpeechBubbleWindow() {
  destroy();
}

bool SpeechBubbleWindow::create(HINSTANCE hInstance, HWND ownerHwnd) {
  if (hwnd_) return true;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = SpeechBubbleWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kSpeechBubbleClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kSpeechBubbleClass,
      L"",
      WS_POPUP,
      0,
      0,
      100,
      44,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  return hwnd_ != nullptr;
}

void SpeechBubbleWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  visible_ = false;
  countdownMode_ = false;
  onSnooze_ = {};
  onCancel_ = {};
}

void SpeechBubbleWindow::setClickThrough(bool clickThrough) {
  if (!hwnd_) return;
  LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
  const LONG_PTR next = clickThrough ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
  if (next != ex) {
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, next);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }
}

void SpeechBubbleWindow::show(
    const std::wstring& text,
    float anchorX,
    float anchorTopY,
    const RECT& workArea,
    float dpiScale,
    int durationMs) {
  if (!hwnd_ || text.empty()) return;
  if (countdownMode_) {
    countdownMode_ = false;
    hoveredBtn_ = 0;
    onSnooze_ = {};
    onCancel_ = {};
    setClickThrough(true);
  }
  text_ = text;
  dpiScale_ = std::max(1.0f, dpiScale);
  durationMs_ = std::max(900, durationMs);
  shownAt_ = std::chrono::steady_clock::now();
  visible_ = true;
  lastAlphaByte_ = -1;
  lastLiftPx_ = -999;

  HDC screen = GetDC(nullptr);
  HFONT font = createUiFont(ui::fontBody(dpiScale_), FW_SEMIBOLD);
  HFONT oldFont = (screen && font) ? static_cast<HFONT>(SelectObject(screen, font)) : nullptr;
  RECT calc{0, 0, static_cast<LONG>(340.0f * dpiScale_), 40};
  if (screen) {
    DrawTextW(screen, text_.c_str(), static_cast<int>(text_.size()), &calc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
  }
  if (oldFont) SelectObject(screen, oldFont);
  if (font) DeleteObject(font);
  if (screen) ReleaseDC(nullptr, screen);

  const int sh = static_cast<int>(std::lround(11.0f * dpiScale_));
  const int tailH = static_cast<int>(std::lround(7.0f * dpiScale_));
  const int dotSpace = static_cast<int>(std::lround(14.0f * dpiScale_));
  const int padX = static_cast<int>(std::lround(14.0f * dpiScale_));
  const int padY = static_cast<int>(std::lround(8.0f * dpiScale_));

  width_ = std::min(static_cast<int>(380.0f * dpiScale_), static_cast<int>(calc.right - calc.left) + dotSpace + padX * 2 + sh * 2);
  height_ = std::max(static_cast<int>(34.0f * dpiScale_), static_cast<int>(calc.bottom - calc.top) + padY * 2) + sh * 2 + tailH;

  int sx = static_cast<int>(std::lround(anchorX - width_ * 0.5f));
  int sy = static_cast<int>(std::lround(anchorTopY - height_));
  sx = std::clamp<int>(sx, workArea.left + 8, std::max<int>(workArea.left + 8, workArea.right - width_ - 8));
  sy = std::clamp<int>(sy, workArea.top + 8, std::max<int>(workArea.top + 8, workArea.bottom - height_ - 8));
  lastX_ = sx;
  lastY_ = sy;

  render(0.1f, 6.0f * dpiScale_);
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void SpeechBubbleWindow::showOrUpdateCountdown(
    const std::wstring& text,
    float progress01,
    float anchorX,
    float anchorTopY,
    const RECT& workArea,
    float dpiScale,
    std::function<void()> onSnooze,
    std::function<void()> onCancel) {
  if (!hwnd_ || text.empty()) return;
  const float nextDpi = std::max(1.0f, dpiScale);
  const bool entering = !countdownMode_ || !visible_;
  const bool textChanged = (text_ != text);
  const bool dpiChanged = std::abs(nextDpi - dpiScale_) > 0.02f;

  countdownMode_ = true;
  visible_ = true;
  text_ = text;
  countdownProgress_ = clampf(progress01, 0.0f, 1.0f);
  dpiScale_ = nextDpi;
  onSnooze_ = std::move(onSnooze);
  onCancel_ = std::move(onCancel);

  if (entering) {
    hoveredBtn_ = 0;
    setClickThrough(false);
    shownAt_ = std::chrono::steady_clock::now();
    lastProgPermille_ = -1;
  }

  if (entering || textChanged || dpiChanged) {
    HDC screen = GetDC(nullptr);
    HFONT font = createUiFont(ui::fontBody(dpiScale_), FW_SEMIBOLD);
    HFONT oldFont = (screen && font) ? static_cast<HFONT>(SelectObject(screen, font)) : nullptr;
    RECT calc{0, 0, static_cast<LONG>(340.0f * dpiScale_), 40};
    if (screen) {
      DrawTextW(screen, text_.c_str(), static_cast<int>(text_.size()), &calc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (oldFont) SelectObject(screen, oldFont);
    if (font) DeleteObject(font);
    if (screen) ReleaseDC(nullptr, screen);

    const int sh = static_cast<int>(std::lround(11.0f * dpiScale_));
    const int tailH = static_cast<int>(std::lround(7.0f * dpiScale_));
    const int minCardW = static_cast<int>(std::lround(236.0f * dpiScale_));
    const int contentW = std::max(minCardW, static_cast<int>(calc.right - calc.left) + static_cast<int>(std::lround(44.0f * dpiScale_)));
    width_ = std::min(static_cast<int>(380.0f * dpiScale_), contentW + sh * 2);
    height_ = static_cast<int>(std::lround(74.0f * dpiScale_)) + sh * 2 + tailH;
  }

  const int sx = std::clamp<int>(
      static_cast<int>(std::lround(anchorX - width_ * 0.5f)),
      workArea.left + 8,
      std::max<int>(workArea.left + 8, workArea.right - width_ - 8));
  const int sy = std::clamp<int>(
      static_cast<int>(std::lround(anchorTopY - height_)),
      workArea.top + 8,
      std::max<int>(workArea.top + 8, workArea.bottom - height_ - 8));

  const int progPermille = static_cast<int>(std::lround(countdownProgress_ * 200.0f));
  if (entering || textChanged || dpiChanged || sx != lastX_ || sy != lastY_ || progPermille != lastProgPermille_) {
    lastX_ = sx;
    lastY_ = sy;
    lastProgPermille_ = progPermille;
    renderCountdown();
  }
  if (entering) {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  }
}

void SpeechBubbleWindow::hide() {
  visible_ = false;
  if (countdownMode_) {
    countdownMode_ = false;
    hoveredBtn_ = 0;
    onSnooze_ = {};
    onCancel_ = {};
    setClickThrough(true);
  }
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void SpeechBubbleWindow::tick(float anchorX, float anchorTopY, const RECT& workArea, float dpiScale) {
  if (!visible_ || !hwnd_) return;
  if (countdownMode_) {
    const int sx = std::clamp<int>(
        static_cast<int>(std::lround(anchorX - width_ * 0.5f)),
        workArea.left + 8,
        std::max<int>(workArea.left + 8, workArea.right - width_ - 8));
    const int sy = std::clamp<int>(
        static_cast<int>(std::lround(anchorTopY - height_)),
        workArea.top + 8,
        std::max<int>(workArea.top + 8, workArea.bottom - height_ - 8));
    if (sx != lastX_ || sy != lastY_ || std::abs(dpiScale - dpiScale_) > 0.02f) {
      lastX_ = sx;
      lastY_ = sy;
      dpiScale_ = std::max(1.0f, dpiScale);
      renderCountdown();
    }
    return;
  }

  const auto elapsedMs = static_cast<int>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - shownAt_).count());
  if (elapsedMs >= durationMs_) {
    hide();
    return;
  }

  float alpha = 1.0f;
  float liftPx = 0.0f;
  if (elapsedMs < 200) {
    const float u = static_cast<float>(elapsedMs) / 200.0f;
    const float ease = 1.0f - (1.0f - u) * (1.0f - u);
    alpha = ease;
    liftPx = (1.0f - ease) * 7.0f * dpiScale_;
  } else if (elapsedMs > durationMs_ - 420) {
    const float u = static_cast<float>(durationMs_ - elapsedMs) / 420.0f;
    alpha = clampf(u, 0.0f, 1.0f);
    liftPx = (1.0f - alpha) * 4.0f * dpiScale_;
  }

  const int sx = std::clamp<int>(
      static_cast<int>(std::lround(anchorX - width_ * 0.5f)),
      workArea.left + 8,
      std::max<int>(workArea.left + 8, workArea.right - width_ - 8));
  const int sy = std::clamp<int>(
      static_cast<int>(std::lround(anchorTopY - height_ + liftPx)),
      workArea.top + 8,
      std::max<int>(workArea.top + 8, workArea.bottom - height_ - 8));
  const int alphaByte = static_cast<int>(std::lround(alpha * 255.0f));
  const int liftInt = static_cast<int>(std::lround(liftPx));
  if (alphaByte != lastAlphaByte_ || sx != lastX_ || sy != lastY_ || liftInt != lastLiftPx_ || std::abs(dpiScale - dpiScale_) > 0.02f) {
    lastX_ = sx;
    lastY_ = sy;
    lastLiftPx_ = liftInt;
    dpiScale_ = std::max(1.0f, dpiScale);
    lastAlphaByte_ = alphaByte;
    render(alpha, liftPx);
  }
}

void SpeechBubbleWindow::render(float alpha, float /*yLiftPx*/) {
  DibCanvas c(width_, height_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const float sh = 11.0f * s;
  const float tailH = 7.0f * s;
  const float cx = sh;
  const float cy = sh;
  const float cw = width_ - sh * 2.0f;
  const float ch = height_ - sh * 2.0f - tailH;

  c.drawFluentCard(
      cx,
      cy,
      cw,
      ch,
      12.0f * s,
      std::max(1.0f, 1.0f * s),
      10.0f * s,
      cx + cw * 0.5f,
      tailH,
      kSurfaceBubble,
      kBorderBubble,
      alpha);

  const float dotX = cx + 15.0f * s;
  const float dotY = cy + ch * 0.5f;
  c.drawCircleFill(dotX, dotY, 3.6f * s, bubbleDotColor(text_), alpha);

  RECT textRc{
      static_cast<LONG>(std::lround(cx + 25.0f * s)),
      static_cast<LONG>(std::lround(cy)),
      static_cast<LONG>(std::lround(cx + cw - 12.0f * s)),
      static_cast<LONG>(std::lround(cy + ch))};
  c.drawTextSS(
      text_,
      textRc,
      ui::fontBody(s),
      FW_SEMIBOLD,
      kInkPrimary,
      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
      alpha);

  c.present(hwnd_, lastX_, lastY_);
}

void SpeechBubbleWindow::renderCountdown() {
  DibCanvas c(width_, height_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const float sh = 11.0f * s;
  const float tailH = 7.0f * s;
  const float cx = sh;
  const float cy = sh;
  const float cw = width_ - sh * 2.0f;
  const float ch = height_ - sh * 2.0f - tailH;

  c.drawFluentCard(
      cx,
      cy,
      cw,
      ch,
      13.0f * s,
      std::max(1.0f, 1.15f * s),
      10.0f * s,
      cx + cw * 0.5f,
      tailH,
      kSurfaceBubble,
      kDangerBorder,
      1.0f);

  // Coral pulsing indicator dot + headline countdown text
  const float dotX = cx + 15.0f * s;
  const float dotY = cy + 19.0f * s;
  c.drawCircleFill(dotX, dotY, 4.0f * s, kCoralDot, 1.0f);

  RECT textRc{
      static_cast<LONG>(std::lround(cx + 25.0f * s)),
      static_cast<LONG>(std::lround(cy + 6.0f * s)),
      static_cast<LONG>(std::lround(cx + cw - 12.0f * s)),
      static_cast<LONG>(std::lround(cy + 32.0f * s))};
  c.drawTextSS(
      text_,
      textRc,
      ui::fontBody(s),
      FW_SEMIBOLD,
      kInkPrimary,
      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
      1.0f);

  // Shrinking progress bar
  const float barX = cx + 12.0f * s;
  const float barY = cy + 35.0f * s;
  const float barW = cw - 24.0f * s;
  const float barH = std::max(3.0f, 4.0f * s);
  c.fillRoundedRect(barX, barY, barW, barH, barH * 0.5f, kTrackBg);
  const float fillW = std::max(barH, barW * clampf(countdownProgress_, 0.0f, 1.0f));
  c.fillRoundedRect(barX, barY, fillW, barH, barH * 0.5f, kCoralDot);

  // Action pills: [+1 min] and [Cancel]
  const int btnY = static_cast<int>(std::lround(cy + 44.0f * s));
  const int btnH = static_cast<int>(std::lround(23.0f * s));
  const int gap = static_cast<int>(std::lround(8.0f * s));
  const int btnW = static_cast<int>(std::lround((cw - 24.0f * s - gap) * 0.5f));
  rcSnooze_ = {
      static_cast<LONG>(std::lround(cx + 12.0f * s)),
      btnY,
      static_cast<LONG>(std::lround(cx + 12.0f * s)) + btnW,
      btnY + btnH};
  rcCancel_ = {
      rcSnooze_.right + gap,
      btnY,
      static_cast<LONG>(std::lround(cx + cw - 12.0f * s)),
      btnY + btnH};

  const int btnFont = ui::fontSmall(s);
  c.fillRoundedRectBorder(
      static_cast<float>(rcSnooze_.left),
      static_cast<float>(rcSnooze_.top),
      static_cast<float>(rcSnooze_.right - rcSnooze_.left),
      static_cast<float>(rcSnooze_.bottom - rcSnooze_.top),
      6.0f * s,
      1.0f,
      hoveredBtn_ == 1 ? kSoftAmberFill : ui::asColor<ArgbColor>(ui::kAmberSoftBg),
      kAccentBorder);
  c.drawTextSS(L"+1 min", rcSnooze_, btnFont, FW_SEMIBOLD, kAmberInk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  c.fillRoundedRectBorder(
      static_cast<float>(rcCancel_.left),
      static_cast<float>(rcCancel_.top),
      static_cast<float>(rcCancel_.right - rcCancel_.left),
      static_cast<float>(rcCancel_.bottom - rcCancel_.top),
      6.0f * s,
      1.0f,
      hoveredBtn_ == 2 ? kHoverStrongBg : kSurfaceSub,
      kBorderRim);
  c.drawTextSS(L"Cancel", rcCancel_, btnFont, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  c.present(hwnd_, lastX_, lastY_);
}

int SpeechBubbleWindow::hitTestCountdownBtn(int x, int y) const {
  if (!countdownMode_) return 0;
  POINT pt{x, y};
  if (PtInRect(&rcSnooze_, pt)) return 1;
  if (PtInRect(&rcCancel_, pt)) return 2;
  return 0;
}

LRESULT CALLBACK SpeechBubbleWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<SpeechBubbleWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<SpeechBubbleWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT SpeechBubbleWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE; // Never steal keyboard focus from the active browser tab!

    case WM_MOUSEMOVE: {
      if (!countdownMode_) return 0;
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int hit = hitTestCountdownBtn(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit != hoveredBtn_) {
        hoveredBtn_ = hit;
        renderCountdown();
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredBtn_ != 0) {
        hoveredBtn_ = 0;
        if (countdownMode_) renderCountdown();
      }
      return 0;

    case WM_LBUTTONUP: {
      const int hit = hitTestCountdownBtn(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
      if (hit == 1 && onSnooze_) {
        auto cb = onSnooze_;
        cb();
      } else if (hit == 2 && onCancel_) {
        auto cb = onCancel_;
        cb();
      }
      return 0;
    }

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// --- FileDrawerPanelWindow ---

FileDrawerPanelWindow::~FileDrawerPanelWindow() {
  destroy();
}

bool FileDrawerPanelWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    FileDrawerController* controller,
    DrawerPanelCallbacks callbacks) {
  if (hwnd_) return true;
  ownerHwnd_ = ownerHwnd;
  controller_ = controller;
  cb_ = std::move(callbacks);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = FileDrawerPanelWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kDrawerPanelClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kDrawerPanelClass,
      L"Ponpon File Drawer",
      WS_POPUP,
      0,
      0,
      340,
      240,
      ownerHwnd,
      nullptr,
      hInstance,
      this);
  if (!hwnd_) return false;
  DragAcceptFiles(hwnd_, TRUE);
  rowMenu_.create(hInstance, hwnd_);
  return true;
}

void FileDrawerPanelWindow::destroy() {
  rowMenu_.destroy();
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
}

void FileDrawerPanelWindow::openNear(
    const ui::PanelAnchor& anchor,
    float drawerX,
    float drawerY) {
  if (!hwnd_ || !controller_) return;
  open_ = true;
  scrollPx_ = 0;
  hoveredRow_ = -1;
  hoveredRowRemove_ = false;
  hoveredClose_ = false;
  hoveredFooter_ = -1;
  rowPressed_ = false;
  pressedRow_ = -1;

  controller_->setPanelOpen(true);
  layoutAndPosition(anchor, drawerX, drawerY);
  render();
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
}

void FileDrawerPanelWindow::refresh(
    const ui::PanelAnchor& anchor,
    float drawerX,
    float drawerY) {
  if (!open_ || !hwnd_ || !controller_) return;
  layoutAndPosition(anchor, drawerX, drawerY);
  clampScroll();
  render();
}

void FileDrawerPanelWindow::close() {
  if (!open_) return;
  rowMenu_.close();
  open_ = false;
  rowPressed_ = false;
  pressedRow_ = -1;
  if (controller_) controller_->setPanelOpen(false);
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
  if (cb_.onClosed) cb_.onClosed();
}

void FileDrawerPanelWindow::clampScroll() {
  if (!controller_) return;
  const int contentH = static_cast<int>(controller_->count()) * rowH_;
  const int viewH = std::max(0, listBottom_ - listTop_);
  const int maxScroll = std::max(0, contentH - viewH);
  scrollPx_ = std::clamp(scrollPx_, 0, maxScroll);
}

void FileDrawerPanelWindow::layoutAndPosition(
    const ui::PanelAnchor& anchor,
    float drawerX,
    float drawerY) {
  lastAnchor_ = anchor;
  lastDrawerX_ = drawerX;
  lastDrawerY_ = drawerY;
  lastWorkArea_ = RECT{anchor.workLeft, anchor.workTop, anchor.workRight, anchor.workBottom};
  dpiScale_ = std::max(1.0f, anchor.dpiScale);

  const float s = dpiScale_;
  const int shadowPad = static_cast<int>(std::lround(14.0f * s));
  cardW_ = static_cast<int>(std::lround(318.0f * s));
  rowH_ = static_cast<int>(std::lround(50.0f * s));
  const int headerH = static_cast<int>(std::lround(44.0f * s));
  const int footerH = static_cast<int>(std::lround(36.0f * s));

  const size_t n = controller_ ? controller_->count() : 0;
  const int desiredRows = std::clamp<int>(static_cast<int>(n), 1, 5);
  const int listPad = static_cast<int>(std::lround(6.0f * s));
  const int listH = desiredRows * rowH_ + listPad * 2 + (n == 0 ? static_cast<int>(std::lround(26.0f * s)) : 0);
  cardH_ = headerH + listH + footerH;

  cardX_ = shadowPad;
  cardY_ = shadowPad;
  winW_ = cardW_ + shadowPad * 2;
  winH_ = cardH_ + shadowPad * 2;

  const ui::PanelPos pos = ui::computeAbovePonponRect(anchor, cardX_, cardY_, cardW_, cardH_);
  tailOffset_ = 0;

  listTop_ = cardY_ + headerH;
  listBottom_ = cardY_ + cardH_ - footerH;
  footerY0_ = listBottom_;
  footerY1_ = cardY_ + cardH_;

  hasMissing_ = false;
  if (controller_) {
    for (size_t i = 0; i < controller_->count(); ++i) {
      if (const FileDrawerEntry* e = controller_->entryAt(i)) {
        if (!e->available) {
          hasMissing_ = true;
          break;
        }
      }
    }
  }

  footerHideX1_ = cardX_ + cardW_ - static_cast<int>(std::lround(12.0f * s));
  footerHideX0_ = footerHideX1_ - static_cast<int>(std::lround(80.0f * s));
  footerClearX1_ = footerHideX0_ - static_cast<int>(std::lround(8.0f * s));
  footerClearX0_ = footerClearX1_ - static_cast<int>(std::lround(88.0f * s));

  SetWindowPos(hwnd_, HWND_TOPMOST, pos.x, pos.y, winW_, winH_, SWP_NOACTIVATE);
}

int FileDrawerPanelWindow::hitTestRow(int x, int y) const {
  if (!controller_ || controller_->count() == 0) return -1;
  const int padTop = static_cast<int>(std::lround(6.0f * dpiScale_));
  if (x < cardX_ + 8 || x > cardX_ + cardW_ - 8 || y < listTop_ + padTop || y >= listBottom_ - padTop) return -1;
  const int relY = y - (listTop_ + padTop) + scrollPx_;
  const int idx = relY / rowH_;
  if (idx < 0 || static_cast<size_t>(idx) >= controller_->count()) return -1;
  return idx;
}

bool FileDrawerPanelWindow::hitTestCloseButton(int x, int y) const {
  const float s = dpiScale_;
  const int bx1 = cardX_ + cardW_ - static_cast<int>(std::lround(10.0f * s));
  const int bx0 = bx1 - static_cast<int>(std::lround(28.0f * s));
  const int by0 = cardY_ + static_cast<int>(std::lround(8.0f * s));
  const int by1 = by0 + static_cast<int>(std::lround(28.0f * s));
  return x >= bx0 && x <= bx1 && y >= by0 && y <= by1;
}

bool FileDrawerPanelWindow::hitTestRowRemove(int x, int y, int row) const {
  if (row < 0) return false;
  const float s = dpiScale_;
  const int padTop = static_cast<int>(std::lround(6.0f * s));
  const int ry = listTop_ + padTop + row * rowH_ - scrollPx_;
  const int bx1 = cardX_ + cardW_ - static_cast<int>(std::lround(14.0f * s));
  const int bx0 = bx1 - static_cast<int>(std::lround(28.0f * s));
  return x >= bx0 && x <= bx1 && y >= ry + 8 && y <= ry + rowH_ - 8;
}

bool FileDrawerPanelWindow::hitTestFooterAction(int x, int y, int& outAction) const {
  if (y < footerY0_ || y > footerY1_) return false;
  if (x >= footerHideX0_ && x <= footerHideX1_) {
    outAction = 1;
    return true;
  }
  if (hasMissing_ && x >= footerClearX0_ && x <= footerClearX1_) {
    outAction = 2;
    return true;
  }
  return false;
}

void FileDrawerPanelWindow::render() {
  if (!hwnd_ || !controller_) return;
  DibCanvas c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const float padTop = 6.0f * s;
  c.drawFluentCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      12.0f * s,
      std::max(1.0f, 1.0f * s),
      13.0f * s,
      0.0f,
      0.0f,
      kSurface,
      dragOverHighlight_ ? kBorderDragOk : kBorderRim);

  // Warm Electron header tint behind title bar
  c.fillRoundedRect(
      static_cast<float>(cardX_ + 2),
      static_cast<float>(cardY_ + 2),
      static_cast<float>(cardW_ - 4),
      static_cast<float>(listTop_ - cardY_ - 2),
      10.0f * s,
      kSurfaceHeader);

  // Header folder icon + title + count
  c.drawIcon(UiIcon::Folder, cardX_ + 22.0f * s, cardY_ + 22.0f * s, 18.0f * s);

  wchar_t titleBuf[64] = {};
  _snwprintf_s(
      titleBuf,
      std::size(titleBuf),
      static_cast<size_t>(-1),
      L"File Drawer");
  RECT titleRc{
      cardX_ + static_cast<LONG>(std::lround(38.0f * s)),
      cardY_,
      cardX_ + static_cast<LONG>(std::lround(140.0f * s)),
      listTop_};
  c.drawTextSS(titleBuf, titleRc, ui::fontTitle(s), FW_SEMIBOLD, kInkPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  wchar_t cntBuf[32] = {};
  _snwprintf_s(
      cntBuf,
      std::size(cntBuf),
      static_cast<size_t>(-1),
      L"%zu / %zu",
      controller_->count(),
      FileDrawerController::kMaxEntries);
  RECT cntRc{
      cardX_ + static_cast<LONG>(std::lround(126.0f * s)),
      cardY_ + static_cast<LONG>(std::lround(1.0f * s)),
      cardX_ + cardW_ - static_cast<LONG>(std::lround(46.0f * s)),
      listTop_};
  c.drawTextSS(cntBuf, cntRc, ui::fontCaption(s), FW_NORMAL, kInkMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  // Close [x] button
  const int cbx1 = cardX_ + cardW_ - static_cast<int>(std::lround(10.0f * s));
  const int cbx0 = cbx1 - static_cast<int>(std::lround(28.0f * s));
  const int cby0 = cardY_ + static_cast<int>(std::lround(8.0f * s));
  const int cby1 = cby0 + static_cast<int>(std::lround(28.0f * s));
  if (hoveredClose_) {
    c.fillRoundedRect(
        static_cast<float>(cbx0),
        static_cast<float>(cby0),
        static_cast<float>(cbx1 - cbx0),
        static_cast<float>(cby1 - cby0),
        7.0f * s,
        kHoverStrongBg);
  }
  c.drawIcon(UiIcon::Close, (cbx0 + cbx1) * 0.5f, (cby0 + cby1) * 0.5f, 12.0f * s, hoveredClose_ ? kInkPrimary : kInkMuted);

  // Header divider
  c.fillRoundedRect(static_cast<float>(cardX_ + 2), static_cast<float>(listTop_ - 1),
                    static_cast<float>(cardW_ - 4), 1.0f, 0.5f, kDivider);

  // Rows or Empty state
  if (controller_->count() == 0) {
    c.fillRoundedRectBorder(
        static_cast<float>(cardX_ + 12.0f * s),
        static_cast<float>(listTop_ + 10.0f * s),
        static_cast<float>(cardW_ - 24.0f * s),
        static_cast<float>(listBottom_ - listTop_ - 20.0f * s),
        8.0f * s,
        1.0f,
        kSurfaceSub,
        kDivider);
    RECT emptyRc{
        cardX_ + static_cast<LONG>(std::lround(22.0f * s)),
        listTop_,
        cardX_ + cardW_ - static_cast<LONG>(std::lround(22.0f * s)),
        listBottom_};
    c.drawTextSS(
        L"Drop files onto Ponpon or here\nto stash them, then drag out anywhere.",
        emptyRc,
        ui::fontSmall(s),
        FW_NORMAL,
        kInkMuted,
        DT_CENTER | DT_VCENTER | DT_WORDBREAK);
  } else {
    const size_t n = controller_->count();
    for (size_t i = 0; i < n; ++i) {
      const FileDrawerEntry* e = controller_->entryAt(i);
      if (!e) continue;
      const int ry = listTop_ + static_cast<int>(std::lround(padTop)) + static_cast<int>(i) * rowH_ - scrollPx_;
      if (ry + rowH_ <= listTop_ + 2 || ry >= listBottom_ - 2) continue;

      const float rx = static_cast<float>(cardX_ + 8.0f * s);
      const float rw = static_cast<float>(cardW_ - 16.0f * s);
      const float clipTop = static_cast<float>(std::max(ry + 2, listTop_ + 2));
      const float clipBot = static_cast<float>(std::min(ry + rowH_ - 2, listBottom_ - 2));
      if (clipBot <= clipTop) continue;

      const bool isHov = (static_cast<int>(i) == hoveredRow_);
      if (isHov) {
        c.fillRoundedRect(rx, clipTop, rw, clipBot - clipTop, 7.0f * s, kHoverBg);
      }

      // Rounded icon tile + crisp vector file-type icon
      const float tileSz = 32.0f * s;
      const float tx = rx + 6.0f * s;
      const float ty = ry + (rowH_ - tileSz) * 0.5f;
      if (ty >= listTop_ + 2 && ty + tileSz <= listBottom_ - 2) {
        c.fillRoundedRectBorder(tx, ty, tileSz, tileSz, 7.0f * s, 1.0f, kSurfaceSub, kDivider);
        c.drawIcon(
            e->available ? categoryToIcon(e->category) : UiIcon::Warning,
            tx + tileSz * 0.5f,
            ty + tileSz * 0.5f,
            18.5f * s);
      }

      const int textX0 = static_cast<int>(std::lround(tx + tileSz + 10.0f * s));
      const int textX1 = cardX_ + cardW_ - static_cast<int>(std::lround(44.0f * s));
      const std::wstring wName = cb_.utf8ToWide ? cb_.utf8ToWide(e->name) : widenAscii(e->name);
      const std::wstring sub = e->available
          ? (widenAscii(FileDrawerController::formatSize(e->sizeBytes)) + L" \u00B7 Drag out or click")
          : L"Missing file (moved or deleted)";

      const LONG tyName0 = std::max<LONG>(listTop_, ry + static_cast<LONG>(std::lround(6.0f * s)));
      const LONG tyName1 = std::min<LONG>(listBottom_, ry + static_cast<LONG>(std::lround(26.0f * s)));
      if (tyName1 > tyName0) {
        c.drawTextSS(
            wName,
            RECT{textX0, tyName0, textX1, tyName1},
            ui::fontBody(s),
            FW_SEMIBOLD,
            e->available ? kInkPrimary : kInkMuted,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      }
      const LONG tySub0 = std::max<LONG>(listTop_, ry + static_cast<LONG>(std::lround(25.0f * s)));
      const LONG tySub1 = std::min<LONG>(listBottom_, ry + static_cast<LONG>(std::lround(44.0f * s)));
      if (tySub1 > tySub0) {
        c.drawTextSS(
            sub,
            RECT{textX0, tySub0, textX1, tySub1},
            ui::fontSmall(s),
            FW_NORMAL,
            e->available ? kInkMuted : kDangerText,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      }

      // Remove [x] button
      const int rbx1 = cardX_ + cardW_ - static_cast<int>(std::lround(14.0f * s));
      const int rbx0 = rbx1 - static_cast<int>(std::lround(26.0f * s));
      const int rby0 = ry + static_cast<int>(std::lround(12.0f * s));
      const int rby1 = ry + rowH_ - static_cast<int>(std::lround(12.0f * s));
      if (rby0 >= listTop_ + 2 && rby1 <= listBottom_ - 2) {
        const bool rmHov = isHov && hoveredRowRemove_;
        if (rmHov) {
          c.fillRoundedRect(
              static_cast<float>(rbx0),
              static_cast<float>(rby0),
              static_cast<float>(rbx1 - rbx0),
              static_cast<float>(rby1 - rby0),
              6.0f * s,
              kDangerHoverBg);
        }
        c.drawIcon(UiIcon::Close, (rbx0 + rbx1) * 0.5f, (rby0 + rby1) * 0.5f, 10.5f * s,
                   rmHov ? kDangerText : (isHov ? kInkPrimary : kInkMuted));
      }
    }
  }

  // Footer divider & buttons
  c.fillRoundedRect(static_cast<float>(cardX_ + 2), static_cast<float>(footerY0_),
                    static_cast<float>(cardW_ - 4), 1.0f, 0.5f, kDivider);

  if (hoveredFooter_ == 1) {
    c.fillRoundedRect(static_cast<float>(footerHideX0_), static_cast<float>(footerY0_ + 6),
                      static_cast<float>(footerHideX1_ - footerHideX0_), static_cast<float>(footerY1_ - footerY0_ - 12),
                      6.0f * s, kHoverStrongBg);
  }
  c.drawTextSS(
      L"Hide Drawer",
      RECT{footerHideX0_, footerY0_, footerHideX1_, footerY1_},
      ui::fontSmall(s),
      FW_NORMAL,
      hoveredFooter_ == 1 ? kInkPrimary : kInkMuted,
      DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  if (hasMissing_) {
    if (hoveredFooter_ == 2) {
      c.fillRoundedRect(static_cast<float>(footerClearX0_), static_cast<float>(footerY0_ + 6),
                        static_cast<float>(footerClearX1_ - footerClearX0_), static_cast<float>(footerY1_ - footerY0_ - 12),
                        6.0f * s, kDangerHoverBg);
    }
    c.drawTextSS(
        L"Clear Missing",
        RECT{footerClearX0_, footerY0_, footerClearX1_, footerY1_},
        ui::fontSmall(s),
        FW_NORMAL,
        kDangerText,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  } else {
    c.drawTextSS(
        L"Drag out to Desktop or apps",
        RECT{cardX_ + static_cast<LONG>(std::lround(14.0f * s)), footerY0_, footerHideX0_ - 6, footerY1_},
        ui::fontCaption(s),
        FW_NORMAL,
        kInkMuted,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  }

  RECT wr{};
  GetWindowRect(hwnd_, &wr);
  c.present(hwnd_, wr.left, wr.top);
}

LRESULT CALLBACK FileDrawerPanelWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    auto* self = static_cast<FileDrawerPanelWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return TRUE;
  }
  auto* self = reinterpret_cast<FileDrawerPanelWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT FileDrawerPanelWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam) == WA_INACTIVE && open_ && !draggingOut_ && !rowMenu_.isOpen()) {
        close();
      }
      return 0;

    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        close();
        return 0;
      }
      break;

    case WM_DROPFILES: {
      HDROP hDrop = reinterpret_cast<HDROP>(wParam);
      if (hDrop && cb_.onDropFiles) {
        cb_.onDropFiles(hDrop);
      } else if (hDrop) {
        DragFinish(hDrop);
      }
      if (open_) {
        refresh(lastAnchor_, lastDrawerX_, lastDrawerY_);
      }
      return 0;
    }

    case WM_MOUSEWHEEL: {
      const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
      scrollPx_ -= (delta / WHEEL_DELTA) * rowH_;
      clampScroll();
      render();
      return 0;
    }

    case WM_MOUSEMOVE: {
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);

      if (rowPressed_ && pressedRow_ >= 0 && controller_ && !draggingOut_) {
        const int dist = static_cast<int>(std::hypot(x - pressPt_.x, y - pressPt_.y));
        if (dist >= static_cast<int>(std::lround(5.0f * dpiScale_))) {
          const size_t idx = static_cast<size_t>(pressedRow_);
          rowPressed_ = false;
          pressedRow_ = -1;
          if (GetCapture() == hwnd) ReleaseCapture();

          if (const FileDrawerEntry* e = controller_->entryAt(idx)) {
            if (e->available) {
              const std::wstring wp = cb_.utf8ToWide ? cb_.utf8ToWide(e->pathUtf8) : widenAscii(e->pathUtf8);
              if (!wp.empty()) {
                draggingOut_ = true;
                const bool dropped = startNativeFileDrag(wp);
                draggingOut_ = false;
                if (cb_.onDragOutFinished) {
                  cb_.onDragOutFinished(idx, dropped);
                }
                if (open_) {
                  render();
                }
              }
            }
          }
          return 0;
        }
      }

      const int nextRow = hitTestRow(x, y);
      const bool nextRowRemove = hitTestRowRemove(x, y, nextRow);
      const bool nextClose = hitTestCloseButton(x, y);
      int nextFooter = -1;
      hitTestFooterAction(x, y, nextFooter);

      if (nextRow != hoveredRow_ || nextRowRemove != hoveredRowRemove_ ||
          nextClose != hoveredClose_ || nextFooter != hoveredFooter_) {
        hoveredRow_ = nextRow;
        hoveredRowRemove_ = nextRowRemove;
        hoveredClose_ = nextClose;
        hoveredFooter_ = nextFooter;
        render();
      }
      return 0;
    }

    case WM_LBUTTONDOWN: {
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);
      if (hitTestCloseButton(x, y)) {
        close();
        return 0;
      }
      int footerAct = -1;
      if (hitTestFooterAction(x, y, footerAct)) {
        if (footerAct == 1 && cb_.onHideDrawer) {
          close();
          cb_.onHideDrawer();
        } else if (footerAct == 2 && cb_.onClearMissing) {
          cb_.onClearMissing();
          refresh(lastAnchor_, lastDrawerX_, lastDrawerY_);
        }
        return 0;
      }
      const int row = hitTestRow(x, y);
      if (row >= 0) {
        if (hitTestRowRemove(x, y, row)) {
          if (cb_.onRemoveEntry) {
            cb_.onRemoveEntry(static_cast<size_t>(row));
          }
          if (controller_ && controller_->count() == 0) {
            close();
          } else if (open_) {
            refresh(lastAnchor_, lastDrawerX_, lastDrawerY_);
          }
          return 0;
        }
        rowPressed_ = true;
        pressedRow_ = row;
        pressPt_ = POINT{x, y};
        SetCapture(hwnd);
      }
      return 0;
    }

    case WM_LBUTTONUP: {
      const bool wasPressed = rowPressed_;
      const int row = pressedRow_;
      rowPressed_ = false;
      pressedRow_ = -1;
      if (GetCapture() == hwnd) ReleaseCapture();

      if (wasPressed && row >= 0 && controller_) {
        if (const FileDrawerEntry* e = controller_->entryAt(static_cast<size_t>(row))) {
          if (e->available && cb_.onOpenEntry) {
            cb_.onOpenEntry(static_cast<size_t>(row));
          }
        }
      }
      return 0;
    }

    case WM_RBUTTONUP: {
      const int x = GET_X_LPARAM(lParam);
      const int y = GET_Y_LPARAM(lParam);
      const int row = hitTestRow(x, y);
      if (row >= 0 && controller_) {
        const FileDrawerEntry* e = controller_->entryAt(static_cast<size_t>(row));
        if (!e) return 0;

        ModernMenuSpec spec{};
        spec.minWidthPx = 216;
        if (e->available) {
          spec.items.push_back({ModernMenuItemKind::Action, 1, UiIcon::OpenExternal, L"Open", L"Enter", false, false, false, false, false, {}});
          spec.items.push_back({ModernMenuItemKind::Action, 2, UiIcon::Reveal, L"Reveal In Explorer", L"", false, false, false, false, false, {}});
          spec.items.push_back({ModernMenuItemKind::Separator, 0, UiIcon::None, L"", L"", false, false, false, false, false, {}});
        }
        spec.items.push_back({ModernMenuItemKind::Action, 3, UiIcon::Trash, L"Remove From Drawer", L"", false, false, true, false, false, {}});
        spec.items.push_back({ModernMenuItemKind::Separator, 0, UiIcon::None, L"", L"", false, false, false, false, false, {}});
        spec.items.push_back({ModernMenuItemKind::Action, 4, UiIcon::Reset, L"Reset Drawer Position", L"", false, false, false, false, false, {}});
        spec.items.push_back({ModernMenuItemKind::Action, 5, UiIcon::Hide, L"Hide File Drawer", L"", false, false, false, false, false, {}});

        POINT pt{x, y};
        ClientToScreen(hwnd, &pt);
        draggingOut_ = true;
        rowMenu_.showAt(
            pt.x,
            pt.y,
            lastWorkArea_,
            dpiScale_,
            std::move(spec),
            [this, row](UINT cmd) {
              draggingOut_ = false;
              if (cmd == 1 && cb_.onOpenEntry) cb_.onOpenEntry(static_cast<size_t>(row));
              else if (cmd == 2 && cb_.onRevealEntry) cb_.onRevealEntry(static_cast<size_t>(row));
              else if (cmd == 3 && cb_.onRemoveEntry) {
                cb_.onRemoveEntry(static_cast<size_t>(row));
                if (controller_ && controller_->count() == 0) close();
                else if (open_) refresh(lastAnchor_, lastDrawerX_, lastDrawerY_);
              } else if (cmd == 4 && cb_.onResetPosition) {
                cb_.onResetPosition();
                if (open_) refresh(lastAnchor_, lastDrawerX_, lastDrawerY_);
              } else if (cmd == 5 && cb_.onHideDrawer) {
                close();
                cb_.onHideDrawer();
              }
            },
            [this]() { draggingOut_ = false; });
      }
      return 0;
    }

    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
      rowPressed_ = false;
      pressedRow_ = -1;
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace ponpon
