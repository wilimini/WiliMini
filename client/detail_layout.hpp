#pragma once

#include <cstdint>
#include "preferences.hpp"

namespace pspapp {

// Shared pixel-exact geometry & authentic WiliMini Material Design 2 theme tokens for the
// continuous landscape-native Detail watch page (480x272). Used verbatim by BOTH ui.cpp
// and PlaybackOsd so loading, playing, collapsing, and inline comment/reply reading share
// one unified Material Design 2 visual language.
namespace detail_layout {

constexpr int kScreenW = 480;
constexpr int kScreenH = 272;
constexpr int kMarginX = 8;
constexpr int kContentW = kScreenW - kMarginX * 2;  // 464 (matches Home 8px Material grid)

// State 0: Expanded Landscape Header (y = 0..164) — 280x158 (exact 16:9) flush top-left
// with right-hand 176px title, UP主, Material 三连 strip (👍/🪙/⭐) and primary/music actions.
constexpr int kExpVideoX = 8;
constexpr int kExpVideoY = 4;
constexpr int kExpVideoW = 280;
constexpr int kExpVideoH = 158;
constexpr int kExpSideX = 296;
constexpr int kExpSideW = kScreenW - kExpSideX - kMarginX;  // 176
constexpr int kExpTabY = 166;
constexpr int kTabH = 24;
constexpr int kExpContentY = kExpTabY + kTabH + 3;  // 193 (leaves 3px Material elevation shadow)

// State 1: Scrolled Sticky Header (y = 0..90) — edge-to-edge 160x90 (exact 16:9) flush top-left
// with balanced 304px right-hand info + inline 三连 & playback actions (zero awkward side gaps!).
constexpr int kColStageH = 90;
constexpr int kColVideoX = 0;
constexpr int kColVideoY = 0;
constexpr int kColVideoW = 160;
constexpr int kColVideoH = 90;
constexpr int kColMetaX = 168;
constexpr int kColMetaW = kScreenW - kColMetaX - kMarginX;  // 304
constexpr int kColTabY = 90;
constexpr int kColContentY = kColTabY + kTabH + 4;  // 118

// Material 2 footer strip (matches ui.cpp bottom bar rhythm, zero middle-dot separators).
constexpr int kFooterY = 255;

// [简介] tab description scroll metrics.
constexpr int kExpDescLines = 3;
constexpr int kColDescLines = 8;
constexpr int kDescLineH = 16;

// [评论] tab full-width Material 2 cards (464px wide, inline expandable with sub-replies).
constexpr int kExpCommentStride = 30;
constexpr int kColCommentH = 42;
constexpr int kColCommentStride = 45;  // 3 Material cards visible (118, 163, 208 -> 250)
constexpr int kColCommentsVisible = 3;

// [推荐] tab full-width Material 2 cards: 100x56 (exact 16:9) cover + 348px text.
constexpr int kRelCovW = 100;
constexpr int kRelCovH = 56;
constexpr int kRelRowH = 62;
constexpr int kRelRowStride = 66;  // 2 Material cards visible (118, 184 -> 246)
constexpr int kColRelVisible = 2;

// Private-use codepoints for crisp 14x14 Material action icons packed in PlaybackOsd atlas.
constexpr uint32_t kIconLike = 0xE100;
constexpr uint32_t kIconCoin = 0xE101;
constexpr uint32_t kIconFav = 0xE102;
constexpr uint32_t kIconMusic = 0xE103;
constexpr uint32_t kIconFull = 0xE104;

#define ICON_LIKE "\xEE\x84\x80"
#define ICON_COIN "\xEE\x84\x81"
#define ICON_FAV "\xEE\x84\x82"
#define ICON_MUSIC "\xEE\x84\x83"
#define ICON_FULL "\xEE\x84\x84"

struct Palette {
    uint32_t bg;
    uint32_t panel;
    uint32_t panelRaised;
    uint32_t appBar;
    uint32_t onAppBar;
    uint32_t appBarDim;
    uint32_t line;
    uint32_t outline;
    uint32_t text;
    uint32_t textDim;
    uint32_t pink;
    uint32_t selectFill;
    uint32_t onSelect;
    uint32_t onPrimary;
    uint32_t shadow;
    uint32_t shadowStrong;
    int cornerRadius;
    bool dark;
    bool hig;
};

constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) | r;
}

// Mirrors ui.cpp applyPreferences() Material 2 / Apple HIG / Aero palette tokens verbatim.
inline Palette paletteFor(const Preferences& settings) {
    const bool dark = settings.darkTheme;
    Palette p{};
    p.dark = dark;
    p.hig = settings.appleHig();
    p.cornerRadius = settings.aero() ? 3 : 4;
    p.bg = dark ? rgba(18, 18, 18) : rgba(245, 245, 245);
    p.panel = dark ? rgba(30, 30, 30) : rgba(255, 255, 255);
    p.panelRaised = dark ? rgba(40, 40, 40) : rgba(238, 238, 238);
    p.appBar = dark ? rgba(31, 31, 31) : rgba(255, 255, 255);
    p.onAppBar = dark ? rgba(245, 245, 245) : rgba(33, 33, 33);
    p.appBarDim = dark ? rgba(158, 158, 158) : rgba(117, 117, 117);
    p.line = dark ? rgba(48, 48, 48) : rgba(224, 224, 224);
    p.outline = dark ? rgba(66, 66, 66) : rgba(189, 189, 189);
    p.text = dark ? rgba(242, 242, 242) : rgba(33, 33, 33);
    p.textDim = dark ? rgba(158, 158, 158) : rgba(117, 117, 117);
    p.pink = dark ? rgba(244, 143, 177) : rgba(216, 27, 96);
    p.selectFill = dark ? rgba(58, 34, 43) : rgba(252, 228, 236);
    p.onSelect = dark ? rgba(244, 143, 177) : rgba(194, 24, 91);
    p.onPrimary = dark ? rgba(28, 18, 22) : rgba(255, 255, 255);
    p.shadow = dark ? rgba(0, 0, 0, 52) : rgba(0, 0, 0, 34);
    p.shadowStrong = dark ? rgba(0, 0, 0, 90) : rgba(0, 0, 0, 58);

    if (settings.appleHig()) {
        p.bg = dark ? rgba(0, 0, 0) : rgba(242, 242, 247);
        p.panel = dark ? rgba(28, 28, 30) : rgba(255, 255, 255);
        p.panelRaised = dark ? rgba(44, 44, 46) : rgba(229, 229, 234);
        p.appBar = dark ? rgba(22, 22, 24) : rgba(249, 249, 251);
        p.onAppBar = dark ? rgba(255, 255, 255) : rgba(0, 0, 0);
        p.appBarDim = dark ? rgba(152, 152, 159) : rgba(108, 108, 112);
        p.line = dark ? rgba(56, 56, 58) : rgba(198, 198, 200);
        p.outline = dark ? rgba(66, 66, 70) : rgba(214, 214, 219);
        p.text = p.onAppBar;
        p.textDim = p.appBarDim;
        p.pink = dark ? rgba(10, 132, 255) : rgba(0, 122, 255);
        p.selectFill = dark ? rgba(16, 44, 74) : rgba(229, 241, 255);
        p.onSelect = p.pink;
        p.onPrimary = rgba(255, 255, 255);
        p.shadow = dark ? rgba(0, 0, 0, 48) : rgba(0, 0, 0, 18);
        p.shadowStrong = dark ? rgba(0, 0, 0, 84) : rgba(0, 0, 0, 34);
    } else if (settings.aero()) {
        p.bg = dark ? rgba(24, 28, 34) : rgba(240, 246, 252);
        p.panel = dark ? rgba(36, 42, 50) : rgba(255, 255, 255);
        p.panelRaised = dark ? rgba(48, 56, 68) : rgba(224, 236, 248);
        p.appBar = dark ? rgba(38, 46, 56) : rgba(226, 240, 253);
        p.onAppBar = dark ? rgba(244, 248, 255) : rgba(12, 34, 68);
        p.appBarDim = dark ? rgba(168, 186, 208) : rgba(64, 90, 122);
        p.line = dark ? rgba(66, 78, 94) : rgba(188, 206, 226);
        p.outline = dark ? rgba(86, 118, 152) : rgba(125, 162, 206);
        p.text = p.onAppBar;
        p.textDim = p.appBarDim;
        p.pink = dark ? rgba(86, 176, 255) : rgba(0, 102, 204);
        p.selectFill = dark ? rgba(30, 62, 92) : rgba(215, 238, 252);
        p.onSelect = dark ? rgba(126, 200, 255) : rgba(0, 51, 153);
        p.onPrimary = rgba(255, 255, 255);
        p.shadow = dark ? rgba(0, 0, 0, 88) : rgba(18, 42, 74, 42);
        p.shadowStrong = dark ? rgba(0, 0, 0, 136) : rgba(18, 42, 74, 82);
    }
    return p;
}

}  // namespace detail_layout
}  // namespace pspapp
