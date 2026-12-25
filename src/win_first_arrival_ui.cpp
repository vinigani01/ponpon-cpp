#include "win_first_arrival_ui.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "win_theme.hpp"

namespace ponpon {
namespace {

constexpr wchar_t kArrivalBubbleClass[] = L"PonponArrivalBubbleWnd";
constexpr wchar_t kFactoryResetConfirmClass[] = L"PonponFactoryResetConfirmWnd";

struct FaArgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

constexpr FaArgb kCreamCard = ui::asColor<FaArgb>(ui::kCreamCard);
constexpr FaArgb kCreamBubble = ui::asColor<FaArgb>(ui::kCreamBubble);
constexpr FaArgb kHeaderTint = ui::asColor<FaArgb>(ui::kHeaderTint);
constexpr FaArgb kBorder = ui::asColor<FaArgb>(ui::kBorder);
constexpr FaArgb kBorderBubble = ui::asColor<FaArgb>(ui::kBorderBubble);
constexpr FaArgb kDivider = ui::asColor<FaArgb>(ui::kDivider);
constexpr FaArgb kHoverStrong = ui::asColor<FaArgb>(ui::kHoverStrong);
constexpr FaArgb kInkPrimary = ui::asColor<FaArgb>(ui::kInkPrimary);
constexpr FaArgb kInkMuted = ui::asColor<FaArgb>(ui::kInkMuted);
constexpr FaArgb kWhite = ui::asColor<FaArgb>(ui::kWhite);
constexpr FaArgb kRed = ui::asColor<FaArgb>(ui::kRed);
constexpr FaArgb kRedHover = {153, 27, 27, 255};
constexpr FaArgb kRedSoftBg = ui::asColor<FaArgb>(ui::kRedBg);
constexpr FaArgb kRedBorder = ui::asColor<FaArgb>(ui::kRedBorder);
constexpr FaArgb kLabelAmber = {136, 88, 48, 255}; // #885830 warm uppercase header ink

float clampfFa(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float sdSegmentFa(float px, float py, float ax, float ay, float bx, float by) {
  const float pax = px - ax;
  const float pay = py - ay;
  const float bax = bx - ax;
  const float bay = by - ay;
  const float denom = bax * bax + bay * bay;
  const float h = denom > 1e-6f ? clampfFa((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
  return std::hypot(pax - bax * h, pay - bay * h);
}

float sdRoundedBoxFa(float px, float py, float cx, float cy, float hw, float hh, float r) {
  const float rr = std::min(r, std::min(hw, hh));
  const float qx = std::abs(px - cx) - (hw - rr);
  const float qy = std::abs(py - cy) - (hh - rr);
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - rr;
}

float sdTriangleFa(float px, float py, float tipX, float tipY, float baseW, float h, bool pointingUp) {
  const float qx = std::abs(px - tipX);
  const float qy = pointingUp ? (py - tipY) : (tipY - py);
  const float hw = baseW * 0.5f;
  const float ex = -hw;
  const float ey = h;
  const float k1 = clampfFa(((qx - hw) * ex + (qy - h) * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
  const float bx = qx - clampfFa(qx, 0.0f, hw);
  const float by = qy - h;
  const float sx = qx - (hw + ex * k1);
  const float sy = qy - (h + ey * k1);
  const float d = std::sqrt(std::min(sx * sx + sy * sy, bx * bx + by * by));
  const bool inside = (qy >= 0.0f && qy <= h && qx <= hw * (qy / std::max(1.0f, h)));
  return inside ? -d : d;
}

HFONT createFaFont(int pxHeight, int weight) {
  return CreateFontW(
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
      CLEARTYPE_QUALITY,
      DEFAULT_PITCH | FF_SWISS,
      L"Segoe UI Variable Text");
}

int measureFaWrappedHeight(const std::wstring& text, int maxW, int pxH, int weight) {
  if (text.empty()) return pxH;
  HDC dc = CreateCompatibleDC(nullptr);
  if (!dc) return pxH;
  HFONT f = createFaFont(pxH, weight);
  HFONT old = static_cast<HFONT>(SelectObject(dc, f));
  RECT rc{0, 0, std::max(40, maxW), 400};
  DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
  SelectObject(dc, old);
  DeleteObject(f);
  DeleteDC(dc);
  return std::max(pxH, static_cast<int>(rc.bottom - rc.top));
}

bool pointInRectFa(const RECT& r, int x, int y) {
  return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

struct FaDib {
  int w = 0;
  int h = 0;
  HDC dc = nullptr;
  HBITMAP bmp = nullptr;
  HBITMAP oldBmp = nullptr;
  uint32_t* bits = nullptr;

  FaDib(int width, int height) : w(width), h(height) {
    if (w <= 0 || h <= 0) return;
    HDC screen = GetDC(nullptr);
    dc = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(nullptr, screen);
    if (!dc) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    bmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &raw, nullptr, 0);
    if (!bmp || !raw) {
      cleanup();
      return;
    }
    bits = static_cast<uint32_t*>(raw);
    std::memset(bits, 0, static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    oldBmp = static_cast<HBITMAP>(SelectObject(dc, bmp));
  }

  ~FaDib() { cleanup(); }

  void cleanup() {
    if (dc && oldBmp) {
      SelectObject(dc, oldBmp);
      oldBmp = nullptr;
    }
    if (bmp) {
      DeleteObject(bmp);
      bmp = nullptr;
    }
    if (dc) {
      DeleteDC(dc);
      dc = nullptr;
    }
    bits = nullptr;
  }

  bool valid() const { return dc != nullptr && bits != nullptr; }

  void blendPixel(int x, int y, FaArgb col, float aMul = 1.0f) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const float sa = clampfFa((static_cast<float>(col.a) / 255.0f) * aMul, 0.0f, 1.0f);
    if (sa <= 0.001f) return;
    uint32_t& dst = bits[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
    const float db = static_cast<float>(dst & 0xFFu) / 255.0f;
    const float dg = static_cast<float>((dst >> 8) & 0xFFu) / 255.0f;
    const float dr = static_cast<float>((dst >> 16) & 0xFFu) / 255.0f;
    const float da = static_cast<float>((dst >> 24) & 0xFFu) / 255.0f;
    const float inv = 1.0f - sa;
    const float sr = static_cast<float>(col.r) / 255.0f;
    const float sg = static_cast<float>(col.g) / 255.0f;
    const float sb = static_cast<float>(col.b) / 255.0f;
    const float oa = sa + da * inv;
    const float orr = sr * sa + dr * inv;
    const float ogg = sg * sa + dg * inv;
    const float obb = sb * sa + db * inv;
    const auto toB = [](float v) -> uint32_t {
      return static_cast<uint32_t>(std::lround(clampfFa(v, 0.0f, 1.0f) * 255.0f));
    };
    dst = (toB(oa) << 24) | (toB(orr) << 16) | (toB(ogg) << 8) | toB(obb);
  }

  void drawCard(
      float x,
      float y,
      float rw,
      float rh,
      float radius,
      float borderW,
      float spread,
      FaArgb fill,
      FaArgb border,
      float alphaMul = 1.0f,
      bool hasTail = false,
      bool tailOnTop = false,
      float tailX = 0.0f,
      float tailLen = 0.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const float hw = rw * 0.5f;
    const float hh = rh * 0.5f;
    const float tipY = tailOnTop ? (y - tailLen) : (y + rh + tailLen);
    const float tailBaseW = std::max(12.0f, tailLen * 1.85f);
    const float sigma = std::max(2.0f, spread * 0.48f);
    const float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    const float shadowOffY = std::max(1.5f, spread * 0.20f);
    const float fa = (static_cast<float>(fill.a) / 255.0f) * alphaMul;
    const float ba = (static_cast<float>(border.a) / 255.0f) * alphaMul;

    for (int py = 0; py < h; ++py) {
      const float fy = py + 0.5f;
      for (int px = 0; px < w; ++px) {
        const float fx = px + 0.5f;
        float d = sdRoundedBoxFa(fx, fy, cx, cy, hw, hh, radius);
        if (hasTail) {
          const float dt = sdTriangleFa(fx, fy, tailX, tipY, tailBaseW, tailLen + 3.0f, tailOnTop) - 1.4f;
          d = std::min(d, dt);
        }
        if (d > -1.0f) {
          float ds = sdRoundedBoxFa(fx, fy - shadowOffY, cx, cy, hw, hh, radius);
          if (hasTail) {
            const float dts = sdTriangleFa(fx, fy - shadowOffY, tailX, tipY, tailBaseW, tailLen + 3.0f, tailOnTop) - 1.4f;
            ds = std::min(ds, dts);
          }
          if (ds > 0.0f && ds < spread) {
            const float g = std::exp(-ds * ds * inv2s2);
            blendPixel(px, py, FaArgb{ui::kShadowR, ui::kShadowG, ui::kShadowB, 255}, g * 0.24f * alphaMul);
          }
        }
        const float outerCov = clampfFa(0.5f - d, 0.0f, 1.0f);
        if (outerCov <= 0.001f) continue;
        blendPixel(px, py, fill, outerCov * fa);
        const float innerCov = clampfFa(0.5f - (d + borderW), 0.0f, 1.0f);
        const float ringCov = std::max(0.0f, outerCov - innerCov);
        if (ringCov > 0.001f) {
          blendPixel(px, py, border, ringCov * ba);
        }
      }
    }
  }

  void fillRR(float x, float y, float rw, float rh, float radius, FaArgb col, float alphaMul = 1.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 1.5f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 1.5f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 1.5f)));
    for (int py = y0; py <= y1; ++py) {
      for (int px = x0; px <= x1; ++px) {
        const float d = sdRoundedBoxFa(px + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float cov = clampfFa(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col, cov * alphaMul);
      }
    }
  }

  void fillRRBorder(float x, float y, float rw, float rh, float radius, float bw, FaArgb fill, FaArgb border, float alphaMul = 1.0f) {
    const float cx = x + rw * 0.5f;
    const float cy = y + rh * 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(x - 1.5f)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw + 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(y - 1.5f)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh + 1.5f)));
    for (int py = y0; py <= y1; ++py) {
      for (int px = x0; px <= x1; ++px) {
        const float d = sdRoundedBoxFa(px + 0.5f, py + 0.5f, cx, cy, rw * 0.5f, rh * 0.5f, radius);
        const float outer = clampfFa(0.5f - d, 0.0f, 1.0f);
        if (outer <= 0.001f) continue;
        const float inner = clampfFa(0.5f - (d + bw), 0.0f, 1.0f);
        if (inner > 0.001f) blendPixel(px, py, fill, inner * alphaMul);
        const float ring = std::max(0.0f, outer - inner);
        if (ring > 0.001f) blendPixel(px, py, border, ring * alphaMul);
      }
    }
  }

  void fillRect(int x0, int y0, int x1, int y1, FaArgb col, float alphaMul = 1.0f) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(w, x1);
    y1 = std::min(h, y1);
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        blendPixel(x, y, col, alphaMul);
      }
    }
  }

  void drawLine(float x0, float y0, float x1, float y1, float thick, FaArgb col, float alphaMul = 1.0f) {
    const float halfT = thick * 0.5f;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 1.5f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 1.5f)));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 1.5f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 1.5f)));
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const float d = sdSegmentFa(px + 0.5f, py + 0.5f, x0, y0, x1, y1) - halfT;
        const float cov = clampfFa(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col, cov * alphaMul);
      }
    }
  }

  void fillCircle(float cx, float cy, float r, FaArgb col, float alphaMul = 1.0f) {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - r - 1.5f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 1.5f)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - r - 1.5f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 1.5f)));
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const float d = std::hypot(px + 0.5f - cx, py + 0.5f - cy) - r;
        const float cov = clampfFa(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.001f) blendPixel(px, py, col, cov * alphaMul);
      }
    }
  }

  void drawCloseX(float cx, float cy, float r, float thick, FaArgb col, float alphaMul = 1.0f) {
    drawLine(cx - r, cy - r, cx + r, cy + r, thick, col, alphaMul);
    drawLine(cx + r, cy - r, cx - r, cy + r, thick, col, alphaMul);
  }

  void drawWarningTriangle(float cx, float cy, float u, float thick, FaArgb col) {
    drawLine(cx, cy - u * 0.62f, cx - u * 0.66f, cy + u * 0.52f, thick, col);
    drawLine(cx, cy - u * 0.62f, cx + u * 0.66f, cy + u * 0.52f, thick, col);
    drawLine(cx - u * 0.66f, cy + u * 0.52f, cx + u * 0.66f, cy + u * 0.52f, thick, col);
    drawLine(cx, cy - u * 0.16f, cx, cy + u * 0.16f, thick, col);
    fillCircle(cx, cy + u * 0.34f, std::max(0.95f, thick * 0.65f), col);
  }

  void drawText(const std::wstring& txt, RECT rc, int pxH, int weight, FaArgb col, UINT flags, float aMul = 1.0f) {
    if (txt.empty()) return;
    const int rw = rc.right - rc.left;
    const int rh = rc.bottom - rc.top;
    if (rw <= 0 || rh <= 0) return;

    const int ss = 2;
    const int sw = rw * ss;
    const int sh = rh * ss;
    HDC mdc = CreateCompatibleDC(nullptr);
    if (!mdc) return;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sw;
    bmi.bmiHeader.biHeight = -sh;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    HBITMAP mbmp = CreateDIBSection(mdc, &bmi, DIB_RGB_COLORS, &raw, nullptr, 0);
    if (!mbmp || !raw) {
      if (mbmp) DeleteObject(mbmp);
      DeleteDC(mdc);
      return;
    }
    uint32_t* mbits = static_cast<uint32_t*>(raw);
    std::memset(mbits, 0, static_cast<size_t>(sw) * static_cast<size_t>(sh) * 4u);
    HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(mdc, mbmp));
    HFONT f = createFaFont(pxH * ss, weight);
    HFONT oldF = static_cast<HFONT>(SelectObject(mdc, f));
    SetBkMode(mdc, TRANSPARENT);
    SetTextColor(mdc, RGB(255, 255, 255));
    RECT local{0, 0, sw, sh};
    DrawTextW(mdc, txt.c_str(), static_cast<int>(txt.size()), &local, flags | DT_NOPREFIX);
    SelectObject(mdc, oldF);
    DeleteObject(f);

    for (int y = 0; y < rh; ++y) {
      for (int x = 0; x < rw; ++x) {
        float sum = 0.0f;
        for (int dy = 0; dy < ss; ++dy) {
          for (int dx = 0; dx < ss; ++dx) {
            const uint32_t px = mbits[static_cast<size_t>(y * ss + dy) * static_cast<size_t>(sw) + static_cast<size_t>(x * ss + dx)];
            const float lum = static_cast<float>((px & 0xFFu) + ((px >> 8) & 0xFFu) + ((px >> 16) & 0xFFu)) / (3.0f * 255.0f);
            sum += lum;
          }
        }
        const float cov = sum / static_cast<float>(ss * ss);
        if (cov > 0.01f) {
          blendPixel(rc.left + x, rc.top + y, col, cov * aMul);
        }
      }
    }

    SelectObject(mdc, oldBmp);
    DeleteObject(mbmp);
    DeleteDC(mdc);
  }

  void present(HWND hwnd, int px, int py) const {
    if (!hwnd || !valid()) return;
    POINT dst{px, py};
    POINT src{0, 0};
    SIZE sz{w, h};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, nullptr, &dst, &sz, dc, &src, 0, &bf, ULW_ALPHA);
  }
};

} // namespace

// ======================== ArrivalBubbleWindow ========================

ArrivalBubbleWindow::~ArrivalBubbleWindow() {
  destroy();
}

bool ArrivalBubbleWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    std::function<void()> onDismiss,
    std::function<void(bool)> onHoverChange) {
  onDismiss_ = std::move(onDismiss);
  onHoverChange_ = std::move(onHoverChange);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &ArrivalBubbleWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kArrivalBubbleClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      kArrivalBubbleClass,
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

void ArrivalBubbleWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  visible_ = false;
  hovered_ = false;
  closeHovered_ = false;
  trackingMouse_ = false;
}

void ArrivalBubbleWindow::hide() {
  if (hovered_ && onHoverChange_) {
    hovered_ = false;
    onHoverChange_(false);
  }
  closeHovered_ = false;
  currentId_.clear();
  currentText_.clear();
  if (hwnd_ && visible_) {
    ShowWindow(hwnd_, SW_HIDE);
  }
  visible_ = false;
}

void ArrivalBubbleWindow::syncAndTick(
    bool hasBubble,
    const FirstArrivalBubble& bubble,
    float anchorX,
    float anchorTopY,
    float anchorBottomY,
    const RECT& workArea,
    float dpiScale,
    bool allowed) {
  if (!hwnd_ || !allowed || !hasBubble || bubble.text.empty()) {
    hide();
    return;
  }

  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  const auto now = std::chrono::steady_clock::now();
  const bool newItem = (bubble.id != currentId_);

  if (newItem) {
    currentId_ = bubble.id;
    currentText_ = bubble.text;
    fadeElapsedMs_ = 0;
    lastAlphaByte_ = -1;
    closeHovered_ = false;
    lastTick_ = now;
  } else {
    const int dtMs = static_cast<int>(std::clamp<long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick_).count(), 0, 250));
    lastTick_ = now;
    if (fadeElapsedMs_ < 200) {
      fadeElapsedMs_ += dtMs;
    }
  }

  const int pad = static_cast<int>(std::lround(12.0f * s));
  const int tailH = static_cast<int>(std::lround(9.0f * s));
  const int maxCardW = static_cast<int>(std::lround(236.0f * s));
  const int minCardW = static_cast<int>(std::lround(146.0f * s));

  // Measure crisp single-line width so short lines ("Where am I?") stay cozy and snug
  int textW = minCardW - static_cast<int>(std::lround(28.0f * s));
  {
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc) {
      HFONT f = createFaFont(ui::fontBody(s), FW_MEDIUM);
      HFONT old = static_cast<HFONT>(SelectObject(dc, f));
      RECT mrc{0, 0, maxCardW, 40};
      DrawTextW(dc, currentText_.c_str(), static_cast<int>(currentText_.size()), &mrc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
      textW = static_cast<int>(mrc.right - mrc.left);
      SelectObject(dc, old);
      DeleteObject(f);
      DeleteDC(dc);
    }
  }
  cardW_ = std::clamp(textW + static_cast<int>(std::lround(30.0f * s)), minCardW, maxCardW);
  const int bodyMaxW = cardW_ - static_cast<int>(std::lround(24.0f * s));
  const int msgH = std::clamp(measureFaWrappedHeight(currentText_, bodyMaxW, ui::fontBody(s), FW_MEDIUM), static_cast<int>(18 * s), static_cast<int>(64 * s));
  cardH_ = static_cast<int>(std::lround(32.0f * s)) + msgH;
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
  tailOffsetX_ = clampfFa(anchorX - static_cast<float>(bx), static_cast<float>(cardX_ + 20 * s), static_cast<float>(cardX_ + cardW_ - 20 * s));

  float alpha = 1.0f;
  if (fadeElapsedMs_ < 180) {
    const float u = static_cast<float>(fadeElapsedMs_) / 180.0f;
    alpha = 0.25f + 0.75f * (1.0f - (1.0f - u) * (1.0f - u));
  }
  const int alphaByte = static_cast<int>(std::lround(alpha * 255.0f));
  const bool moved = (bx != posX_ || by != posY_);
  posX_ = bx;
  posY_ = by;

  if (newItem || !visible_ || alphaByte != lastAlphaByte_) {
    lastAlphaByte_ = alphaByte;
    render(alpha);
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    visible_ = true;
  } else if (moved) {
    SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_NOACTIVATE | SWP_NOSIZE);
  }
}

void ArrivalBubbleWindow::render(float alpha) {
  if (!hwnd_) return;
  FaDib c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const float tailH = 9.0f * s;
  c.drawCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      11.0f * s,
      std::max(1.0f, 1.0f * s),
      11.0f * s,
      kCreamBubble,
      kBorderBubble,
      alpha,
      true,
      tailOnTop_,
      tailOffsetX_,
      tailH);

  const int xL = cardX_ + static_cast<int>(std::lround(12.0f * s));
  const int xR = cardX_ + cardW_ - static_cast<int>(std::lround(10.0f * s));
  const int topY = cardY_ + static_cast<int>(std::lround(7.0f * s));

  // Header: small uppercase PONPON + subtle × button
  c.drawText(
      L"PONPON",
      RECT{xL, topY, xR - static_cast<int>(22 * s), topY + static_cast<int>(15 * s)},
      ui::fontCaption(s),
      FW_SEMIBOLD,
      kLabelAmber,
      DT_LEFT | DT_VCENTER | DT_SINGLELINE,
      alpha);

  const int cbs = static_cast<int>(std::lround(18.0f * s));
  rcClose_ = RECT{xR - cbs, topY - static_cast<int>(1 * s), xR, topY - static_cast<int>(1 * s) + cbs};
  if (closeHovered_) {
    c.fillRR(static_cast<float>(rcClose_.left), static_cast<float>(rcClose_.top), static_cast<float>(cbs), static_cast<float>(cbs), 5.0f * s, kHoverStrong, alpha);
  }
  c.drawCloseX(
      (rcClose_.left + rcClose_.right) * 0.5f,
      (rcClose_.top + rcClose_.bottom) * 0.5f,
      3.5f * s,
      std::max(1.1f, 1.2f * s),
      closeHovered_ ? kInkPrimary : kInkMuted,
      alpha);

  // Dialogue text (matches unified body font)
  const int msgTop = cardY_ + static_cast<int>(std::lround(24.0f * s));
  c.drawText(
      currentText_,
      RECT{xL, msgTop, xR - static_cast<int>(2 * s), cardY_ + cardH_ - static_cast<int>(7 * s)},
      ui::fontBody(s),
      FW_MEDIUM,
      kInkPrimary,
      DT_LEFT | DT_TOP | DT_WORDBREAK,
      alpha);

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK ArrivalBubbleWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  ArrivalBubbleWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = static_cast<ArrivalBubbleWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<ArrivalBubbleWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT ArrivalBubbleWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      if (!hovered_) {
        hovered_ = true;
        if (onHoverChange_) onHoverChange_(true);
      }
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      const bool nowClose = pointInRectFa(rcClose_, mx, my);
      if (nowClose != closeHovered_) {
        closeHovered_ = nowClose;
        render(fadeElapsedMs_ < 180 ? (0.25f + 0.75f * (static_cast<float>(fadeElapsedMs_) / 180.0f)) : 1.0f);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hovered_) {
        hovered_ = false;
        if (onHoverChange_) onHoverChange_(false);
      }
      if (closeHovered_) {
        closeHovered_ = false;
        render(1.0f);
      }
      return 0;
    case WM_LBUTTONUP: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      if (pointInRectFa(rcClose_, mx, my)) {
        if (onDismiss_) onDismiss_();
      }
      return 0;
    }
    case WM_SETCURSOR:
      if (closeHovered_) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      break;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ======================== FactoryResetConfirmWindow ========================

FactoryResetConfirmWindow::~FactoryResetConfirmWindow() {
  destroy();
}

bool FactoryResetConfirmWindow::create(
    HINSTANCE hInstance,
    HWND ownerHwnd,
    std::function<void()> onConfirm,
    std::function<void()> onCancel) {
  onConfirm_ = std::move(onConfirm);
  onCancel_ = std::move(onCancel);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &FactoryResetConfirmWindow::wndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kFactoryResetConfirmClass;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
      kFactoryResetConfirmClass,
      L"Factory Reset",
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

void FactoryResetConfirmWindow::destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  open_ = false;
  trackingMouse_ = false;
  hoveredId_ = 0;
}

void FactoryResetConfirmWindow::openCentered(const RECT& workArea, float dpiScale) {
  if (!hwnd_) return;
  dpiScale_ = std::max(1.0f, dpiScale);
  const float s = dpiScale_;
  const int pad = static_cast<int>(std::lround(14.0f * s));
  cardW_ = static_cast<int>(std::lround(344.0f * s));
  cardH_ = static_cast<int>(std::lround(168.0f * s));
  winW_ = cardW_ + pad * 2;
  winH_ = cardH_ + pad * 2;
  cardX_ = pad;
  cardY_ = pad;
  posX_ = (workArea.left + workArea.right - winW_) / 2;
  posY_ = (workArea.top + workArea.bottom - winH_) / 2;
  hoveredId_ = 0;
  open_ = true;

  render();
  SetWindowPos(hwnd_, HWND_TOPMOST, posX_, posY_, winW_, winH_, SWP_SHOWWINDOW);
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
}

void FactoryResetConfirmWindow::close() {
  if (!open_) return;
  open_ = false;
  hoveredId_ = 0;
  if (hwnd_) {
    ShowWindow(hwnd_, SW_HIDE);
  }
}

void FactoryResetConfirmWindow::render() {
  if (!hwnd_) return;
  FaDib c(winW_, winH_);
  if (!c.valid()) return;

  const float s = dpiScale_;
  const int fBody = ui::fontBody(s);
  const int fSmall = ui::fontSmall(s);

  c.drawCard(
      static_cast<float>(cardX_),
      static_cast<float>(cardY_),
      static_cast<float>(cardW_),
      static_cast<float>(cardH_),
      12.0f * s,
      std::max(1.0f, 1.0f * s),
      13.0f * s,
      kCreamCard,
      kBorder);

  const int headerH = static_cast<int>(std::lround(42.0f * s));
  c.fillRR(
      static_cast<float>(cardX_ + 2),
      static_cast<float>(cardY_ + 2),
      static_cast<float>(cardW_ - 4),
      static_cast<float>(headerH),
      10.0f * s,
      kHeaderTint);
  c.fillRect(cardX_ + 2, cardY_ + headerH, cardX_ + cardW_ - 2, cardY_ + headerH + 1, kDivider);

  const int xL = cardX_ + static_cast<int>(std::lround(14.0f * s));
  const int xR = cardX_ + cardW_ - static_cast<int>(std::lround(14.0f * s));

  // Header warning icon + title + close X
  c.drawWarningTriangle(xL + 8.0f * s, cardY_ + headerH * 0.5f + 1.0f, 10.5f * s, 1.35f * s, kRed);
  c.drawText(
      L"Factory Reset",
      RECT{xL + static_cast<int>(24 * s), cardY_ + 2, xR - static_cast<int>(28 * s), cardY_ + headerH},
      fBody,
      FW_SEMIBOLD,
      kInkPrimary,
      DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  const int cbs = static_cast<int>(std::lround(24.0f * s));
  rcClose_ = RECT{xR - cbs, cardY_ + (headerH - cbs) / 2, xR, cardY_ + (headerH - cbs) / 2 + cbs};
  if (hoveredId_ == 1) {
    c.fillRR(static_cast<float>(rcClose_.left), static_cast<float>(rcClose_.top), static_cast<float>(cbs), static_cast<float>(cbs), 6.0f * s, kHoverStrong);
  }
  c.drawCloseX(
      (rcClose_.left + rcClose_.right) * 0.5f,
      (rcClose_.top + rcClose_.bottom) * 0.5f,
      4.2f * s,
      1.25f * s,
      hoveredId_ == 1 ? kInkPrimary : kInkMuted);

  // Body warning text
  const int bodyTop = cardY_ + headerH + static_cast<int>(std::lround(14.0f * s));
  const int bodyBottom = cardY_ + cardH_ - static_cast<int>(std::lround(56.0f * s));
  c.drawText(
      L"Reset all Ponpon data? This clears reminders, tracked sites, Break Together, file drawer, and settings, then starts Ponpon fresh.",
      RECT{xL, bodyTop, xR, bodyBottom},
      fSmall,
      FW_NORMAL,
      kInkMuted,
      DT_LEFT | DT_TOP | DT_WORDBREAK);

  // Footer divider + Cancel / Reset buttons
  const int footY = cardY_ + cardH_ - static_cast<int>(std::lround(48.0f * s));
  c.fillRect(cardX_ + 2, footY, cardX_ + cardW_ - 2, footY + 1, kDivider);

  const int btnH = static_cast<int>(std::lround(28.0f * s));
  const int btnY = footY + (cardY_ + cardH_ - footY - btnH) / 2;
  const int resetW = static_cast<int>(std::lround(84.0f * s));
  const int cancelW = static_cast<int>(std::lround(74.0f * s));
  const int gap = static_cast<int>(std::lround(8.0f * s));

  rcReset_ = RECT{xR - resetW, btnY, xR, btnY + btnH};
  rcCancel_ = RECT{rcReset_.left - gap - cancelW, btnY, rcReset_.left - gap, btnY + btnH};

  c.fillRRBorder(
      static_cast<float>(rcCancel_.left),
      static_cast<float>(rcCancel_.top),
      static_cast<float>(cancelW),
      static_cast<float>(btnH),
      7.0f * s,
      1.0f,
      hoveredId_ == 2 ? kHeaderTint : kCreamCard,
      kBorder);
  c.drawText(L"Cancel", rcCancel_, fSmall, FW_SEMIBOLD, kInkPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  c.fillRRBorder(
      static_cast<float>(rcReset_.left),
      static_cast<float>(rcReset_.top),
      static_cast<float>(resetW),
      static_cast<float>(btnH),
      7.0f * s,
      1.0f,
      hoveredId_ == 3 ? kRedHover : kRed,
      hoveredId_ == 3 ? kRedHover : kRedBorder);
  c.drawText(L"Reset", rcReset_, fSmall, FW_SEMIBOLD, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  // Suppress unused warning on kRedSoftBg if compiler warns
  (void)kRedSoftBg;

  c.present(hwnd_, posX_, posY_);
}

LRESULT CALLBACK FactoryResetConfirmWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  FactoryResetConfirmWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = static_cast<FactoryResetConfirmWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<FactoryResetConfirmWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
  return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT FactoryResetConfirmWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        close();
        if (onCancel_) onCancel_();
        return 0;
      }
      break;
    case WM_MOUSEMOVE: {
      if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
      }
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      int next = 0;
      if (pointInRectFa(rcClose_, mx, my)) next = 1;
      else if (pointInRectFa(rcCancel_, mx, my)) next = 2;
      else if (pointInRectFa(rcReset_, mx, my)) next = 3;
      if (next != hoveredId_) {
        hoveredId_ = next;
        render();
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hoveredId_ != 0) {
        hoveredId_ = 0;
        render();
      }
      return 0;
    case WM_LBUTTONUP: {
      const int mx = GET_X_LPARAM(lParam);
      const int my = GET_Y_LPARAM(lParam);
      if (pointInRectFa(rcClose_, mx, my) || pointInRectFa(rcCancel_, mx, my)) {
        close();
        if (onCancel_) onCancel_();
      } else if (pointInRectFa(rcReset_, mx, my)) {
        close();
        if (onConfirm_) onConfirm_();
      }
      return 0;
    }
    case WM_SETCURSOR:
      if (hoveredId_ != 0) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      break;
    case WM_CLOSE:
      close();
      if (onCancel_) onCancel_();
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace ponpon
