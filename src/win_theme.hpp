#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ponpon::ui {

struct ThemeColor {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

template <typename ColorT>
constexpr ColorT asColor(ThemeColor c) {
  return ColorT{c.r, c.g, c.b, c.a};
}

// ---- Exact Electron warm cream parchment & honey-amber palette ----
// Surfaces
constexpr ThemeColor kCreamCard{255, 250, 244, 248};       // #fffaf4
constexpr ThemeColor kCreamBubble{255, 249, 238, 248};     // #fff9ee
constexpr ThemeColor kHeaderTint{251, 242, 227, 255};      // #fbf2e3
constexpr ThemeColor kSubCard{246, 235, 215, 238};         // #f6ebd7
constexpr ThemeColor kSubCardSoft{247, 239, 224, 235};     // #f7efe0
constexpr ThemeColor kInputBg{255, 255, 255, 255};         // #ffffff
constexpr ThemeColor kSoftAmber{239, 211, 167, 238};       // #efd3a7
constexpr ThemeColor kSoftAmberHover{239, 224, 197, 255};  // #efe0c5
constexpr ThemeColor kHoverTint{217, 119, 6, 28};          // amber-100/75 hover
constexpr ThemeColor kHoverStrong{146, 64, 14, 38};        // stronger warm hover
constexpr ThemeColor kSwitchOff{214, 203, 189, 255};       // warm stone track
constexpr ThemeColor kSwitchOffHover{199, 186, 170, 255};
constexpr ThemeColor kTrackBg{120, 53, 15, 26};            // progress track bg

// Borders & dividers
constexpr ThemeColor kBorder{120, 53, 15, 42};             // amber-900/15
constexpr ThemeColor kBorderSubtle{120, 53, 15, 28};
constexpr ThemeColor kBorderBubble{92, 70, 53, 192};       // #5c4635/75
constexpr ThemeColor kDivider{120, 53, 15, 26};
constexpr ThemeColor kAmberBorder{180, 83, 9, 130};        // amber-700/50

// Brand Amber (primary buttons, active states, toggles)
constexpr ThemeColor kAmber{180, 83, 9, 255};              // #b45309 amber-700
constexpr ThemeColor kAmberHover{146, 64, 14, 255};        // #92400e amber-800
constexpr ThemeColor kAmberAccent{217, 119, 6, 255};       // #d97706 amber-600
constexpr ThemeColor kAmberSoftBg{245, 158, 11, 42};       // soft amber pill bg
constexpr ThemeColor kAmberSoftBgHover{245, 158, 11, 70};

// Text inks
constexpr ThemeColor kInkPrimary{41, 37, 36, 255};         // #292524 stone-800
constexpr ThemeColor kInkMuted{120, 113, 108, 255};        // #78716c stone-500
constexpr ThemeColor kInkDim{168, 162, 158, 255};          // #a8a29e stone-400
constexpr ThemeColor kInkDisabled{180, 172, 164, 255};
constexpr ThemeColor kWhite{255, 255, 255, 255};

// Semantic status colors
constexpr ThemeColor kEmerald{5, 150, 105, 255};           // #059669 emerald-600
constexpr ThemeColor kEmeraldBg{209, 250, 229, 255};       // #d1fae5
constexpr ThemeColor kEmeraldBorder{16, 185, 129, 125};
constexpr ThemeColor kRed{185, 28, 28, 255};               // #b91c1c red-700
constexpr ThemeColor kRedBg{254, 226, 226, 255};           // #fee2e2
constexpr ThemeColor kRedBorder{185, 28, 28, 92};
constexpr ThemeColor kCoralDot{207, 108, 84, 255};         // #cf6c54

// Warm espresso drop shadow RGB
constexpr uint8_t kShadowR = 62;
constexpr uint8_t kShadowG = 42;
constexpr uint8_t kShadowB = 24;

// ---- Electron Lucide-style icon colors ----
constexpr ThemeColor kIconClock{180, 83, 9, 255};          // amber-700
constexpr ThemeColor kIconShield{180, 83, 9, 255};         // amber-700
constexpr ThemeColor kIconFolder{3, 105, 161, 255};        // sky-700
constexpr ThemeColor kIconCookie{217, 119, 6, 255};        // amber-600
constexpr ThemeColor kIconMoon{99, 102, 241, 255};         // indigo-500
constexpr ThemeColor kIconCoffee{217, 119, 6, 255};        // amber-600
constexpr ThemeColor kIconBook{5, 150, 105, 255};          // emerald-600
constexpr ThemeColor kIconSparkle{244, 63, 94, 255};       // rose-500
constexpr ThemeColor kIconHouse{180, 83, 9, 255};          // amber-700
constexpr ThemeColor kIconReset{5, 150, 105, 255};         // emerald-600
constexpr ThemeColor kIconSun{217, 119, 6, 255};           // amber-600
constexpr ThemeColor kIconKick{225, 29, 72, 255};          // rose-600
constexpr ThemeColor kIconZoom{217, 119, 6, 255};          // amber-600
constexpr ThemeColor kIconHide{120, 113, 108, 255};        // stone-500
constexpr ThemeColor kIconQuit{185, 28, 28, 255};          // red-700

// FileDrawerOverlay.tsx exact muted earthy file category colors
constexpr ThemeColor kIconFileImg{179, 92, 71, 255};       // #b35c47
constexpr ThemeColor kIconFileCode{74, 116, 150, 255};     // #4a7496
constexpr ThemeColor kIconFileZip{140, 100, 59, 255};      // #8c643b
constexpr ThemeColor kIconFileXls{76, 124, 87, 255};       // #4c7c57
constexpr ThemeColor kIconFileVid{123, 93, 153, 255};      // #7b5d99
constexpr ThemeColor kIconFileAud{163, 99, 130, 255};      // #a36382
constexpr ThemeColor kIconFileDoc{91, 113, 134, 255};      // #5b7186
constexpr ThemeColor kIconFileGeneric{109, 89, 72, 255};   // #6d5948

// ---- Unified font scale across ALL menus, panels, bubbles, and toasts ----
inline int fontTitle(float dpiScale) {
  return static_cast<int>(std::lround(15.0f * dpiScale));
}

inline int fontBody(float dpiScale) {
  return static_cast<int>(std::lround(13.5f * dpiScale));
}

inline int fontSmall(float dpiScale) {
  return static_cast<int>(std::lround(12.0f * dpiScale));
}

inline int fontCaption(float dpiScale) {
  return static_cast<int>(std::lround(11.0f * dpiScale));
}

// ---- Shared compact panel & toast sizes ----
constexpr float kPanelWidth = 368.0f;
constexpr float kPanelHeight = 568.0f;
constexpr float kBreakPanelHeightIdle = 292.0f;
constexpr float kBreakPanelHeightActive = 364.0f;
constexpr float kToastWidth = 368.0f;
constexpr float kToastHeight = 110.0f;

// ---- Unified above-Ponpon panel anchor helper ----
// Every panel anchors its VISIBLE card lower edge (excluding drop-shadow padding)
// at the exact same gap above Ponpon's head top, centered horizontally above Ponpon
// and clamped inside the work area margins.
struct PanelAnchor {
  int ponponCenterX = 0;
  int ponponTopY = 0;
  int workLeft = 0;
  int workTop = 0;
  int workRight = 1280;
  int workBottom = 720;
  float dpiScale = 1.0f;
};

struct PanelPos {
  int x = 0;
  int y = 0;
};

constexpr float kAbovePonponGapPx = 18.0f;
constexpr int kPanelWorkMarginPx = 8;

inline PanelPos computeAbovePonponRect(
    const PanelAnchor& anchor,
    int cardOffsetX,
    int cardOffsetY,
    int cardW,
    int cardH) {
  const float s = std::max(1.0f, anchor.dpiScale);
  const int gap = static_cast<int>(std::lround(kAbovePonponGapPx * s));
  const int margin = kPanelWorkMarginPx;

  int cardLeft = anchor.ponponCenterX - cardW / 2;
  const int cardBottom = anchor.ponponTopY - gap;
  int cardTop = cardBottom - cardH;

  const int maxCardLeft = std::max(anchor.workLeft + margin, anchor.workRight - margin - cardW);
  const int maxCardTop = std::max(anchor.workTop + margin, anchor.workBottom - margin - cardH);
  cardLeft = std::clamp(cardLeft, anchor.workLeft + margin, maxCardLeft);
  cardTop = std::clamp(cardTop, anchor.workTop + margin, maxCardTop);

  return PanelPos{cardLeft - cardOffsetX, cardTop - cardOffsetY};
}

} // namespace ponpon::ui
