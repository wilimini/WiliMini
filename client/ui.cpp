#include "ui.hpp"
#include "detail_layout.hpp"
#include <wili_log.h>
#include <wili_sys.h>
#include "ge_yuv_renderer.hpp"
#include "bitmap_font.hpp"
#include "cover_cache.hpp"
#include "button_icons.hpp"
#include "title_font.hpp"
#include "comment_layout.hpp"
#include "assets/wiliwili/sidebar.hpp"
#include "assets/detail_icons.generated.hpp"
#include "settings_pages.hpp"
#include "pinyin_ime.hpp"
#include "preferences.hpp"

#include <algorithm>
#include <cctype>
#include <csetjmp>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <pspgum.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspreg.h>
#include <psprtc.h>
#include <psputility.h>
#include <psputility_osk.h>

extern "C" {
#include <jpeglib.h>
}

namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr int kCoverWidth = 224;
constexpr int kCoverHeight = 126;
#if BILI_EXTENDED_FEATURES
constexpr int kMaxCovers = 20;
#else
constexpr int kMaxCovers = 12;
#endif

constexpr uint32_t color(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) | r;
}

uint32_t kBackground = color(242, 243, 245);
uint32_t kPanel = color(255, 255, 255);
uint32_t kPanelRaised = color(232, 235, 239);
uint32_t kLine = color(221, 224, 229);
uint32_t kText = color(43, 46, 53);
uint32_t kTextDim = color(117, 123, 134);
uint32_t kPink = color(204, 65, 113);
// Semantic tokens shared by the shell-layout themes (Material, Apple HIG, Aero).
uint32_t kMatAppBar = color(216, 27, 96);
uint32_t kMatAppBarBottom = color(216, 27, 96);
uint32_t kMatGlassHighlight = color(255, 255, 255, 110);
uint32_t kMatOnAppBar = color(255, 255, 255);
uint32_t kMatAppBarDim = color(255, 205, 222);
uint32_t kMatSurfaceHigh = color(255, 255, 255);
uint32_t kMatPrimaryContainer = color(252, 228, 236);
uint32_t kMatOnPrimaryContainer = color(194, 24, 91);
uint32_t kMatOnPrimary = color(255, 255, 255);
uint32_t kMatOutline = color(189, 189, 189);
uint32_t kMatRailBg = color(255, 255, 255);
uint32_t kMatFocusRing = color(15, 98, 254);
uint32_t kMatFocusTabFill = color(255, 255, 255);
uint32_t kMatHeaderSubtext = color(216, 27, 96);
// Focus state layer over surface.
uint32_t kMatFocus = color(225, 225, 225);
uint32_t kMatShadow = color(0, 0, 0, 38);
uint32_t kMatShadowStrong = color(0, 0, 0, 64);
constexpr uint32_t kBlue = color(0, 174, 236);
constexpr uint32_t kBlack = color(0, 0, 0);
// Music mode uses its own warm charcoal + subtle rose-pink dark palette, whatever the theme.
constexpr uint32_t kMusicBg = color(20, 17, 19);
constexpr uint32_t kMusicText = color(255, 255, 255);
constexpr uint32_t kMusicDim = color(210, 198, 204);
constexpr uint32_t kMusicAccent = color(251, 114, 153);
constexpr uint32_t kMusicTrack = color(68, 56, 62);
constexpr uint32_t kMusicChip = color(54, 45, 50);
int bodySize = 14;
// Text-entry settings, refreshed with every UI frame so a dialog sees the current values.
pspapp::InputMethod inputMethodPreference = pspapp::InputMethod::Pinyin;
bool confirmWithCirclePreference = false;
pspapp::Locale uiLocale = pspapp::Locale::ZhHans;
bool showCovers = true;
enum class ShellTheme { None, Material, AppleHig, Aero };
ShellTheme shellTheme = ShellTheme::None;
bool materialMotion = false;  // Shell theme motion, see cubicBezier()
std::atomic<bool> uiAnimating{false};
bool frameAnimating = false;
uint64_t animHoldUntilUs = 0;

void applyPreferences(const pspapp::Preferences& settings) {
    bodySize = settings.bodySize;
    inputMethodPreference = settings.inputMethod;
    confirmWithCirclePreference = settings.confirmWithCircle;
    uiLocale = settings.locale;
    showCovers = settings.showCovers;
    shellTheme = settings.appleHig() ? ShellTheme::AppleHig
               : settings.aero() ? ShellTheme::Aero
               : settings.material() ? ShellTheme::Material
                                     : ShellTheme::None;
    materialMotion = shellTheme != ShellTheme::None;
    kBackground = settings.darkTheme ? color(35, 37, 42) : color(242, 243, 245);
    kPanel = settings.darkTheme ? color(42, 44, 50) : color(255, 255, 255);
    kPanelRaised = settings.darkTheme ? color(48, 51, 58) : color(232, 235, 239);
    kLine = settings.darkTheme ? color(66, 69, 78) : color(221, 224, 229);
    kText = settings.darkTheme ? color(235, 237, 242) : color(43, 46, 53);
    kTextDim = settings.darkTheme ? color(163, 170, 184) : color(117, 123, 134);
    kPink = settings.darkTheme ? color(255, 128, 170) : color(204, 65, 113);
    if (shellTheme == ShellTheme::AppleHig) {
        // Apple HIG: systemGroupedBackground (#F2F2F7 / #000000), secondary grouped surfaces
        // (#FFFFFF / #1C1C1E), systemBlue (#007AFF / #0A84FF), and frosted hairline bars.
        kBackground = settings.darkTheme ? color(0, 0, 0) : color(242, 242, 247);
        kPanel = settings.darkTheme ? color(28, 28, 30) : color(255, 255, 255);
        kPanelRaised = settings.darkTheme ? color(44, 44, 46) : color(229, 229, 234);
        kLine = settings.darkTheme ? color(56, 56, 58) : color(198, 198, 200);
        kText = settings.darkTheme ? color(255, 255, 255) : color(0, 0, 0);
        kTextDim = settings.darkTheme ? color(152, 152, 159) : color(108, 108, 112);
        kPink = settings.darkTheme ? color(10, 132, 255) : color(0, 122, 255);
        kMatAppBar = settings.darkTheme ? color(22, 22, 24) : color(249, 249, 251);
        kMatAppBarBottom = kMatAppBar;
        kMatOnAppBar = kText;
        kMatAppBarDim = kTextDim;
        kMatRailBg = settings.darkTheme ? color(20, 20, 22) : color(246, 246, 250);
        kMatSurfaceHigh = settings.darkTheme ? color(44, 44, 46) : color(255, 255, 255);
        kMatPrimaryContainer = settings.darkTheme ? color(16, 44, 74) : color(229, 241, 255);
        kMatOnPrimaryContainer = kPink;
        kMatOnPrimary = color(255, 255, 255);
        kMatOutline = settings.darkTheme ? color(66, 66, 70) : color(214, 214, 219);
        kMatFocus = settings.darkTheme ? color(44, 44, 48) : color(225, 236, 248);
        kMatFocusRing = kPink;
        kMatFocusTabFill = settings.darkTheme ? color(99, 99, 102) : color(255, 255, 255);
        kMatHeaderSubtext = kPink;
        kMatShadow = settings.darkTheme ? color(0, 0, 0, 48) : color(0, 0, 0, 18);
        kMatShadowStrong = settings.darkTheme ? color(0, 0, 0, 84) : color(0, 0, 0, 34);
    } else if (shellTheme == ShellTheme::Aero) {
        // Windows Vista/7 Aero: DWM two-tone glossy glass frames, crisp #FFFFFF / #1A1E24
        // content canvas, #003399 Main Instruction headings, and sky-blue luminous selection.
        kBackground = settings.darkTheme ? color(24, 28, 34) : color(240, 246, 252);
        kPanel = settings.darkTheme ? color(36, 42, 50) : color(255, 255, 255);
        kPanelRaised = settings.darkTheme ? color(48, 56, 68) : color(232, 241, 250);
        kLine = settings.darkTheme ? color(66, 78, 94) : color(188, 206, 226);
        kText = settings.darkTheme ? color(240, 245, 252) : color(15, 25, 40);
        kTextDim = settings.darkTheme ? color(166, 180, 198) : color(76, 94, 114);
        kPink = settings.darkTheme ? color(86, 176, 255) : color(0, 102, 204);
        kMatAppBar = settings.darkTheme ? color(58, 68, 82) : color(226, 240, 253);
        kMatAppBarBottom = settings.darkTheme ? color(28, 34, 42) : color(184, 211, 239);
        kMatGlassHighlight = settings.darkTheme ? color(160, 192, 224, 96) : color(255, 255, 255, 200);
        kMatOnAppBar = settings.darkTheme ? color(244, 248, 255) : color(12, 34, 68);
        kMatAppBarDim = settings.darkTheme ? color(168, 186, 208) : color(64, 90, 122);
        kMatRailBg = settings.darkTheme ? color(30, 36, 44) : color(214, 231, 248);
        kMatSurfaceHigh = settings.darkTheme ? color(48, 56, 68) : color(255, 255, 255);
        kMatPrimaryContainer = settings.darkTheme ? color(30, 62, 92) : color(215, 238, 252);
        kMatOnPrimaryContainer = settings.darkTheme ? color(126, 200, 255) : color(0, 51, 153);
        kMatOnPrimary = color(255, 255, 255);
        kMatOutline = settings.darkTheme ? color(86, 118, 152) : color(125, 162, 206);
        kMatFocus = settings.darkTheme ? color(42, 72, 102) : color(198, 226, 250);
        kMatFocusRing = settings.darkTheme ? color(86, 176, 255) : color(60, 127, 177);
        kMatHeaderSubtext = settings.darkTheme ? color(126, 200, 255) : color(0, 51, 153);
        kMatShadow = settings.darkTheme ? color(0, 0, 0, 88) : color(18, 42, 74, 42);
        kMatShadowStrong = settings.darkTheme ? color(0, 0, 0, 136) : color(18, 42, 74, 82);
    } else if (shellTheme == ShellTheme::Material) {
        // Material Design 2 palette: crisp paper #FAFAFA + Pink 600 colored App Bar in light;
        // #121212 baseline + elevated #1E1E1E/#2E2E2E surfaces + Pink 200 accent in dark.
        kBackground = settings.darkTheme ? color(18, 18, 18) : color(250, 250, 250);
        kPanel = settings.darkTheme ? color(30, 30, 30) : color(255, 255, 255);
        kPanelRaised = settings.darkTheme ? color(39, 39, 39) : color(245, 245, 245);
        kLine = settings.darkTheme ? color(54, 54, 54) : color(224, 224, 224);
        kText = settings.darkTheme ? color(238, 238, 238) : color(33, 33, 33);
        kTextDim = settings.darkTheme ? color(166, 166, 166) : color(117, 117, 117);
        kPink = settings.darkTheme ? color(244, 143, 177) : color(216, 27, 96);
        kMatAppBar = settings.darkTheme ? color(31, 31, 31) : color(216, 27, 96);
        kMatAppBarBottom = kMatAppBar;
        kMatOnAppBar = settings.darkTheme ? color(245, 245, 245) : color(255, 255, 255);
        kMatAppBarDim = settings.darkTheme ? color(158, 158, 158) : color(255, 204, 221);
        kMatRailBg = kPanel;
        kMatSurfaceHigh = settings.darkTheme ? color(46, 46, 46) : color(255, 255, 255);
        kMatPrimaryContainer = settings.darkTheme ? color(58, 34, 43) : color(252, 228, 236);
        // M2 activated items keep the surface text and tint the label with the primary colour.
        kMatOnPrimaryContainer = settings.darkTheme ? color(244, 143, 177) : color(216, 27, 96);
        kMatOnPrimary = settings.darkTheme ? color(28, 18, 22) : color(255, 255, 255);
        // M2 outlined components use on-surface at 12%; focus is the same layer over the surface.
        kMatOutline = settings.darkTheme ? color(56, 56, 56) : color(224, 224, 224);
        kMatFocus = settings.darkTheme ? color(57, 57, 57) : color(225, 225, 225);
        kMatFocusRing = kPink;
        kMatHeaderSubtext = kPink;
        kMatShadow = settings.darkTheme ? color(0, 0, 0, 76) : color(0, 0, 0, 32);
        kMatShadowStrong = settings.darkTheme ? color(0, 0, 0, 118) : color(0, 0, 0, 56);
    } else if (settings.tileHome()) {
        // Metro palette: flat black or white, high-contrast text, one accent blue.
        kBackground = settings.darkTheme ? color(0, 0, 0) : color(255, 255, 255);
        kPanel = settings.darkTheme ? color(16, 16, 16) : color(255, 255, 255);
        kPanelRaised = settings.darkTheme ? color(36, 36, 38) : color(228, 230, 233);
        kLine = settings.darkTheme ? color(58, 58, 62) : color(206, 208, 212);
        kText = settings.darkTheme ? color(255, 255, 255) : color(24, 24, 28);
        kTextDim = settings.darkTheme ? color(150, 152, 158) : color(112, 114, 120);
        kPink = settings.darkTheme ? color(92, 150, 255) : color(0, 80, 239);
    }
}

// ---- Material Design 2 motion ----------------------------------------------------------------
// Curves and durations follow Material Components (mdc-animation, mdc-tab-indicator,
// mdc-elevation): standard cubic-bezier(0.4, 0, 0.2, 1) for on-screen movement, deceleration
// (0, 0, 0.2, 1) for entering content; 250 ms for the tab indicator and list moves, 280 ms for
// elevation, and a 210 ms fade-through for page changes. Other home styles keep their motion.
uint64_t motionNowUs() { return sceKernelGetSystemTimeWide(); }

// y of a CSS-style cubic-bezier with endpoints (0, 0) and (1, 1) at progress x.
float cubicBezier(float x1, float y1, float x2, float y2, float x) {
    if (x <= 0.f) return 0.f;
    if (x >= 1.f) return 1.f;
    auto at = [](float a, float b, float t) {
        const float u = 1.f - t;
        return 3.f * u * u * t * a + 3.f * u * t * t * b + t * t * t;
    };
    float lo = 0.f, hi = 1.f, t = x;
    for (int i = 0; i < 16; ++i) {  // bisection: monotonic in x for these curves
        if (at(x1, x2, t) < x) lo = t; else hi = t;
        t = 0.5f * (lo + hi);
    }
    return at(y1, y2, t);
}
float mdStandard(float x) {
    if (shellTheme == ShellTheme::AppleHig) return cubicBezier(0.22f, 1.f, 0.36f, 1.f, x);
    return cubicBezier(0.4f, 0.f, 0.2f, 1.f, x);
}
float mdDecelerate(float x) {
    return cubicBezier(0.f, 0.f, 0.2f, 1.f, x);
}
void markAnimating(uint64_t nowUs = 0) {
    frameAnimating = true;
    const uint64_t now = nowUs ? nowUs : sceKernelGetSystemTimeWide();
    if (now + 90000 > animHoldUntilUs) animHoldUntilUs = now + 90000;
}
float motionProgress(uint64_t startUs, unsigned durationMs) {
    if (!startUs) return 1.f;
    const uint64_t now = motionNowUs();
    const float t = static_cast<float>(now - startUs) / (durationMs * 1000.f);
    if (t <= 0.f) { markAnimating(now); return 0.f; }
    if (t >= 1.f) return 1.f;
    markAnimating(now);
    return t;
}
uint32_t mixColor(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float ca = static_cast<float>((a >> shift) & 255), cb = static_cast<float>((b >> shift) & 255);
        out |= static_cast<uint32_t>(ca + (cb - ca) * t + 0.5f) << shift;
    }
    return out;
}

std::string uiText(const pspapp::App& app, pspapp::TextId id,
                   std::initializer_list<pspapp::TextArg> args = {}) {
    return pspapp::formatText(id, app.preferences().locale, args);
}

uint32_t commands[65536] __attribute__((aligned(16)));
void* draw_buffer = nullptr;
unsigned int lastSwapVcount = 0;
bool hasSwapped = false;

int uiTvMode = WILI_TV_OUT_OFF;
bool uiTvAspect43 = false;
#if BILI_EXTENDED_FEATURES
unsigned uiTvPage = 0;
uint64_t lastTvPollUs = 0;

constexpr unsigned kTvFrameBytes = 768 * 480 * 4;
constexpr unsigned kTvLacedBytes = 768 * 503 * 4;
// Offscreen 480x272 RGBA8888 UI surface placed at 3 MiB in unlocked 4 MiB EDRAM,
// right above the two 720x480 / 720x503 TV scanout pages (0x000000..0x2E1400).
constexpr unsigned kUiOffscreenRel = 0x300000u;
constexpr unsigned kUiOffscreenDepthRel = 0x388000u;

void* uiVram(unsigned offset) {
    return reinterpret_cast<void*>(0x44000000u + offset);
}

bool isUiTvInterlaced(int mode) {
    return mode == WILI_TV_OUT_COMPOSITE_INTERLACED ||
           mode == WILI_TV_OUT_COMPONENT_INTERLACED;
}

/* Reads PSP XMB "Settings -> Connected Display Settings" from /CONFIG/DISPLAY:
 *   aspect_ratio: 0 = 16:9 (default), 1 = 4:3
 *   scan_mode:    0 = Progressive (480p, default), 1 = Interlace (480i) */
void querySystemDisplaySettings(bool& aspect43, bool& interlace) {
    aspect43 = false;
    interlace = false;
    struct RegParam reg{};
    reg.regtype = 1;
    std::strncpy(reg.name, SYSTEM_REGISTRY, sizeof(reg.name) - 1);
    reg.namelen = static_cast<unsigned int>(std::strlen(SYSTEM_REGISTRY));
    reg.unk2 = 1;
    reg.unk3 = 1;
    REGHANDLE h = 0;
    if (sceRegOpenRegistry(&reg, 1, &h) != 0) return;
    REGHANDLE hd = 0;
    if (sceRegOpenCategory(h, "/CONFIG/DISPLAY", 1, &hd) == 0) {
        auto readInt = [&](const char* key, unsigned int& out) -> bool {
            REGHANDLE hk = 0;
            unsigned int type = 0;
            SceSize size = 0;
            return sceRegGetKeyInfo(hd, key, &hk, &type, &size) == 0 &&
                   type == REG_TYPE_INT && size == sizeof(out) &&
                   sceRegGetKeyValue(hd, hk, &out, sizeof(out)) == 0;
        };
        unsigned int val = 0;
        if (readInt("aspect_ratio", val)) aspect43 = (val == 1);
        if (readInt("scan_mode", val)) interlace = (val == 1);
        sceRegCloseCategory(hd);
    }
    sceRegCloseRegistry(h);
}
#endif

void configureUiDisplay() {
#if BILI_EXTENDED_FEATURES
    if (uiTvMode != WILI_TV_OUT_OFF) {
        const bool interlaced = isUiTvInterlaced(uiTvMode);
        sceDisplayWaitVblankStart();
        std::memset(uiVram(0), 0, kTvFrameBytes);
        std::memset(uiVram(kTvFrameBytes), 0, interlaced ? kTvLacedBytes : kTvFrameBytes);
        std::memset(uiVram(kUiOffscreenRel), 0, 512 * 273 * 4);
        draw_buffer = reinterpret_cast<void*>(kUiOffscreenRel);
        uiTvPage = 0;
        sceGuStart(GU_DIRECT, commands);
        sceGuDepthBuffer(reinterpret_cast<void*>(kUiOffscreenDepthRel), 512);
        sceGuDrawBuffer(GU_PSM_8888, draw_buffer, 512);
        sceGuOffset(2048 - 240, 2048 - 136);
        sceGuViewport(2048, 2048, 480, 272);
        sceGuScissor(0, 0, 480, 272);
        sceGuEnable(GU_SCISSOR_TEST);
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuDisplay(GU_TRUE);
        sceDisplaySetFrameBuf(uiVram(kTvFrameBytes), 768,
                              PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        hasSwapped = false;
        return;
    }
#endif
    const uintptr_t dispRel = reinterpret_cast<uintptr_t>(draw_buffer) ^ (512 * 272 * 4);
    std::memset(reinterpret_cast<void*>(0x44000000u + dispRel), 0, 512 * 272 * 4);
    guSwapBuffersBehaviour(PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceGuStart(GU_DIRECT, commands);
    sceGuDepthBuffer(reinterpret_cast<void*>(2 * 512 * 272 * 4), 512);
    sceGuDrawBuffer(GU_PSM_8888, draw_buffer, 512);
    sceGuDispBuffer(480, 272, reinterpret_cast<void*>(dispRel), 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    hasSwapped = false;
}

void presentUiSurface() {
#if BILI_EXTENDED_FEATURES
    if (uiTvMode != WILI_TV_OUT_OFF) {
        const bool interlaced = isUiTvInterlaced(uiTvMode);
        if (!interlaced && hasSwapped && sceDisplayGetVcount() == lastSwapVcount)
            sceDisplayWaitVblankStart();
        const unsigned tvDrawRel = interlaced ? 0u : uiTvPage * kTvFrameBytes;
        // Scale the 16:9 (480x272) UI surface using the exact same aspect-ratio
        // rule as playing a 16:9 video: 720x480 full-frame on a 16:9 TV, or
        // 720x360 centered letterbox on a 4:3 TV.
        const auto rect = pspapp::computeYuvViewportRect(
            16, 9, 720, 480, 480, uiTvAspect43 ? 4 : 16, uiTvAspect43 ? 3 : 9);

        sceGuStart(GU_DIRECT, commands);
        sceGuTexSync();
        sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(tvDrawRel), 768);
        sceGuOffset(2048 - 360, 2048 - 240);
        sceGuViewport(2048, 2048, 720, 480);
        sceGuScissor(0, 0, 720, 480);
        sceGuEnable(GU_SCISSOR_TEST);
        sceGuDisable(GU_DEPTH_TEST);
        sceGuDisable(GU_BLEND);
        sceGuDisable(GU_ALPHA_TEST);
        sceGuDisable(GU_CULL_FACE);

        auto fillTvBar = [](int x, int y, int w, int h) {
            struct BarVtx { short x, y, z; };
            auto* bv = static_cast<BarVtx*>(sceGuGetMemory(2 * sizeof(BarVtx)));
            bv[0] = {static_cast<short>(x), static_cast<short>(y), 0};
            bv[1] = {static_cast<short>(x + w), static_cast<short>(y + h), 0};
            sceGuDisable(GU_TEXTURE_2D);
            sceGuColor(0xff000000u);
            sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, bv);
        };
        if (rect.y > 0) fillTvBar(0, 0, 720, rect.y);
        if (rect.y + rect.h < 480) fillTvBar(0, rect.y + rect.h, 720, 480 - (rect.y + rect.h));

        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexMode(GU_PSM_8888, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, uiVram(kUiOffscreenRel));
        sceGuTexFlush();
        sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexWrap(GU_CLAMP, GU_CLAMP);

        struct BlitVtx { float u, v; float x, y, z; };
        constexpr int kStrips = 12;
        auto* verts = static_cast<BlitVtx*>(sceGuGetMemory(2 * kStrips * sizeof(BlitVtx)));
        for (int s = 0; s < kStrips; ++s) {
            const float u0 = 0.5f + (479.0f * s) / kStrips;
            const float u1 = 0.5f + (479.0f * (s + 1)) / kStrips;
            const float x0 = static_cast<float>(rect.x + (rect.w * s) / kStrips);
            const float x1 = static_cast<float>(rect.x + (rect.w * (s + 1)) / kStrips);
            verts[2 * s]     = {u0, 0.5f,   x0, static_cast<float>(rect.y),          0.0f};
            verts[2 * s + 1] = {u1, 271.5f, x1, static_cast<float>(rect.y + rect.h), 0.0f};
        }
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       2 * kStrips, nullptr, verts);

        // Restore the 480x272 offscreen target and UI GE state before finishing.
        sceGuTexSync();
        sceGuDisable(GU_TEXTURE_2D);
        sceGuColor(0xffffffffu);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
        sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(kUiOffscreenRel), 512);
        sceGuOffset(2048 - 240, 2048 - 136);
        sceGuViewport(2048, 2048, 480, 272);
        sceGuScissor(0, 0, 480, 272);
        sceGuFinish();
        sceGuSync(0, 0);

        if (interlaced) {
            sceDisplayWaitVblankStart();
            sceGuStart(GU_DIRECT, commands);
            sceGuCopyImage(GU_PSM_8888, 0, 0, 720, 240, 768 * 2,
                           uiVram(768 * 4), 0, 0, 768, uiVram(kTvFrameBytes));
            sceGuCopyImage(GU_PSM_8888, 0, 0, 720, 240, 768 * 2,
                           uiVram(0), 0, 0, 768, uiVram(kTvFrameBytes + 768 * 262 * 4));
            sceGuTexSync();
            sceGuFinish();
            sceGuSync(0, 0);
            if (!hasSwapped) {
                sceDisplaySetFrameBuf(uiVram(kTvFrameBytes), 768,
                                      PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
            }
        } else {
            sceDisplaySetFrameBuf(uiVram(uiTvPage * kTvFrameBytes), 768,
                                  PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
            uiTvPage ^= 1;
        }
        lastSwapVcount = sceDisplayGetVcount();
        hasSwapped = true;
        return;
    }
#endif
    draw_buffer = sceGuSwapBuffers();
    lastSwapVcount = sceDisplayGetVcount();
    hasSwapped = true;
}

// 16-byte aligned pixel buffer for GE textures (the GE needs aligned addresses). Move-only.
struct TextureBuffer {
    uint16_t* data = nullptr;
    size_t bytes = 0;
    TextureBuffer() = default;
    TextureBuffer(const TextureBuffer&) = delete;
    TextureBuffer& operator=(const TextureBuffer&) = delete;
    TextureBuffer(TextureBuffer&& other) noexcept : data(other.data), bytes(other.bytes) {
        other.data = nullptr;
        other.bytes = 0;
    }
    TextureBuffer& operator=(TextureBuffer&& other) noexcept {
        if (this != &other) {
            std::free(data);
            data = other.data;
            bytes = other.bytes;
            other.data = nullptr;
            other.bytes = 0;
        }
        return *this;
    }
    ~TextureBuffer() { std::free(data); }
    bool allocate(size_t size) {
        std::free(data);
        bytes = 0;
        data = static_cast<uint16_t*>(memalign(16, size));
        if (data) bytes = size;
        return data != nullptr;
    }
};

// A cover slot is decoded off the UI thread (see coverDecoderMain). The UI thread owns slot
// allocation and only reads `texture` while the state is Ready; the decoder publishes a result only
// into a slot whose ticket still matches its request, so an evicted or reset slot drops the result.
// Everything except reading a Ready texture happens under coverMutex.
enum class CoverState : uint8_t { Empty, Loading, Ready, Failed };

struct CoverSlot {
    std::string key;
    TextureBuffer texture;           // 5650, row pitch texWidth; drawn by the GE
    int texWidth = 0, texHeight = 0; // power-of-two texture size declared to the GE
    int width = kCoverWidth, height = kCoverHeight;
    CoverState state = CoverState::Empty;
    unsigned ticket = 0;   // identifies the request that fills this slot; 0 when unused
    unsigned lastUse = 0;  // coverFrame of the most recent lookup, for LRU eviction
};

CoverSlot covers[kMaxCovers];
std::mutex coverMutex;
unsigned coverTicket = 0;
// Incremented once per frame by the UI thread. Atomic so the UI thread never takes coverMutex just
// to count frames: the decoder runs at a lower priority and the mutex has no priority inheritance.
std::atomic<unsigned> coverFrame{0};

struct JpegFailure {
    jpeg_error_mgr base;
    jmp_buf jump;
};

void jpegFailure(j_common_ptr context) {
    auto* failure = reinterpret_cast<JpegFailure*>(context->err);
    longjmp(failure->jump, 1);
}

// ---------------------------------------------------------------------------------------------
// GE renderer. Every pixel of the UI is drawn by the GE as solid or textured sprites; the CPU never
// writes the frame, so there is no CPU/GE ordering to get wrong. Sprites are collected in `pending`
// and sent as one GU_SPRITES draw whenever the texture changes (batches keep painter's order).
// Clipping is done on the CPU by trimming the sprite, so scissor state never splits a batch.
// ---------------------------------------------------------------------------------------------
struct Vtx {  // GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, padded to 16 bytes
    uint16_t u, v;
    uint32_t color;
    int16_t x, y, z;
    int16_t pad;
};
static_assert(sizeof(Vtx) == 16, "GE vertex layout");

enum class TexKind : uint8_t { None, Glyph4, Mask8, Color4444, Color5650, Color8888 };
struct TexState {
    TexKind kind = TexKind::None;
    const void* data = nullptr;
    int width = 0, height = 0;  // power-of-two size declared to the GE; the buffer pitch equals width
    bool linear = false;
    bool operator==(const TexState& other) const {
        return kind == other.kind && data == other.data && width == other.width && height == other.height &&
               linear == other.linear;
    }
};

constexpr int kMaxSprites = 768;  // sprites per batch (two vertices each)
// Leave room in the display list for state commands and the final FINISH/END.
constexpr size_t kListBudget = sizeof(commands) - 24 * 1024;
Vtx pending[2 * kMaxSprites];
int pendingCount = 0;
TexState pendingTex;
size_t listUsed = 0;
// Atlas cells and slots are protected from eviction while they were used in the current epoch. The
// epoch advances every frame and whenever the GE list is restarted (the GE has then finished every
// sprite queued before), so a cell used before a restart can be evicted after it.
unsigned renderEpoch = 1;

#ifdef BILI_UI_FRAME_STATS
unsigned statSprites = 0, statBatches = 0, statGlyphMisses = 0, statRestarts = 0;
uint64_t statGeWaitUs = 0;
size_t statListBytes = 0;
unsigned statCoverLockMisses = 0;  // lookups that showed a placeholder because the decoder held the lock
#endif

void geResetState() {
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuShadeModel(GU_FLAT);
    sceGuColor(0xffffffffu);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuScissor(0, 0, kWidth, kHeight);
}

// Colour lookup tables for the alpha-only textures: white with the index as coverage.
alignas(16) uint32_t clutGlyph[16];
alignas(16) uint32_t clutMask[256];
bool clutReady = false;

void clutInit() {
    if (clutReady) return;
    for (unsigned i = 0; i < 16; ++i) clutGlyph[i] = 0x00ffffffu | ((i * 17) << 24);
    for (unsigned i = 0; i < 256; ++i) clutMask[i] = 0x00ffffffu | (i << 24);
    sceKernelDcacheWritebackRange(clutGlyph, sizeof(clutGlyph));
    sceKernelDcacheWritebackRange(clutMask, sizeof(clutMask));
    clutReady = true;
}

void geApplyTexture(const TexState& tex) {
    if (tex.kind == TexKind::None) {
        sceGuDisable(GU_TEXTURE_2D);
        return;
    }
    sceGuEnable(GU_TEXTURE_2D);
    switch (tex.kind) {
    case TexKind::Glyph4:
        clutInit();
        sceGuTexSync();
        sceGuClutMode(GU_PSM_8888, 0, 0x0f, 0);
        sceGuClutLoad(2, clutGlyph);
        sceGuTexMode(GU_PSM_T4, 0, 0, 0);
        break;
    case TexKind::Mask8:
        clutInit();
        sceGuTexSync();
        sceGuClutMode(GU_PSM_8888, 0, 0xff, 0);
        sceGuClutLoad(32, clutMask);
        sceGuTexMode(GU_PSM_T8, 0, 0, 0);
        break;
    case TexKind::Color4444: sceGuTexMode(GU_PSM_4444, 0, 0, 0); break;
    case TexKind::Color5650: sceGuTexMode(GU_PSM_5650, 0, 0, 0); break;
    default: sceGuTexMode(GU_PSM_8888, 0, 0, 0); break;
    }
    sceGuTexImage(0, tex.width, tex.height, tex.width, tex.data);
    sceGuTexFlush();  // PSP GE texture cache is untagged by base address; must flush on every bind
    // Opaque bitmaps ignore the texture's alpha: a copy of the frame buffer carries whatever alpha the GE
    // left there, which is not meaningful. Glyphs, masks and 4444 icons use their alpha channel.
    const bool opaque = tex.kind == TexKind::Color5650 || tex.kind == TexKind::Color8888;
    sceGuTexFunc(GU_TFX_MODULATE, opaque ? GU_TCC_RGB : GU_TCC_RGBA);
    const int filter = tex.linear ? GU_LINEAR : GU_NEAREST;
    sceGuTexFilter(filter, filter);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
}

// Ends the current list, waits for the GE and starts a new one. Nothing queued is lost: callers
// emit pending sprites first (or draw them right after, as geEmit does).
void geRestartRaw() {
#ifdef BILI_UI_FRAME_STATS
    const uint64_t start = sceKernelGetSystemTimeWide();
    statListBytes = std::max(statListBytes, listUsed);
    ++statRestarts;
#endif
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceGuStart(GU_DIRECT, commands);
    geResetState();
    listUsed = 0;
    ++renderEpoch;
#ifdef BILI_UI_FRAME_STATS
    statGeWaitUs += sceKernelGetSystemTimeWide() - start;
#endif
}

void geEmit() {
    if (pendingCount == 0) return;
    const size_t bytes = static_cast<size_t>(pendingCount) * sizeof(Vtx);
    if (listUsed + bytes + 512 > kListBudget) geRestartRaw();
    geApplyTexture(pendingTex);
    auto* vertices = static_cast<Vtx*>(sceGuGetMemory(static_cast<int>(bytes)));
    std::memcpy(vertices, pending, bytes);
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   pendingCount, nullptr, vertices);
    listUsed += bytes + 512;
#ifdef BILI_UI_FRAME_STATS
    statSprites += static_cast<unsigned>(pendingCount / 2);
    ++statBatches;
#endif
    pendingCount = 0;
}

// Draws everything queued so far and waits for the GE: afterwards no sprite is pending, so atlas
// cells and slots may be reused and VRAM written by the GE may be read back.
void geBarrier() {
    geEmit();
    geRestartRaw();
}

// Finishes the frame's list (the caller waits for the GE).
void geEndList() {
    geEmit();
#ifdef BILI_UI_FRAME_STATS
    statListBytes = std::max(statListBytes, listUsed);
#endif
    sceGuFinish();
}

// Queues a sprite: destination (dx,dy,dw,dh) on screen, source (su,sv,sw,sh) in the texture, trimmed
// to the clip rectangle. Untextured sprites (TexKind::None) take their colour from `color`.
void geSprite(const TexState& tex, int dx, int dy, int dw, int dh, int su, int sv, int sw, int sh, uint32_t color,
              int clipLeft, int clipTop, int clipRight, int clipBottom) {
    if (dw <= 0 || dh <= 0) return;
    const int x0 = std::max(dx, std::max(0, clipLeft)), y0 = std::max(dy, std::max(0, clipTop));
    const int x1 = std::min(dx + dw, std::min(kWidth, clipRight)), y1 = std::min(dy + dh, std::min(kHeight, clipBottom));
    if (x0 >= x1 || y0 >= y1) return;
    if (pendingCount + 2 > 2 * kMaxSprites || !(pendingTex == tex)) {
        geEmit();
        pendingTex = tex;
    }
    int u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    if (tex.kind != TexKind::None) {
        u0 = su + (x0 - dx) * sw / dw;
        u1 = su + (x1 - dx) * sw / dw;
        v0 = sv + (y0 - dy) * sh / dh;
        v1 = sv + (y1 - dy) * sh / dh;
    }
    Vtx* v = pending + pendingCount;
    v[0] = {static_cast<uint16_t>(u0), static_cast<uint16_t>(v0), color, static_cast<int16_t>(x0), static_cast<int16_t>(y0), 0, 0};
    v[1] = {static_cast<uint16_t>(u1), static_cast<uint16_t>(v1), color, static_cast<int16_t>(x1), static_cast<int16_t>(y1), 0, 0};
    pendingCount += 2;
}

void geSprite(const TexState& tex, int dx, int dy, int dw, int dh, int su, int sv, uint32_t color,
              int clipLeft = 0, int clipTop = 0, int clipRight = kWidth, int clipBottom = kHeight) {
    geSprite(tex, dx, dy, dw, dh, su, sv, dw, dh, color, clipLeft, clipTop, clipRight, clipBottom);
}

// ---- Texture memory. Atlas memory is written only through the uncached alias, so the GE always
// sees it without cache maintenance; any stale dirty lines of the block are flushed once first.
uint8_t* uncachedAlias(void* memory) {
    return reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(memory) | 0x40000000u);
}

uint8_t* allocateAtlasMemory(size_t bytes) {
    auto* memory = static_cast<uint8_t*>(memalign(64, bytes));
    if (!memory) return nullptr;
    std::memset(memory, 0, bytes);
    sceKernelDcacheWritebackInvalidateRange(memory, static_cast<unsigned>(bytes));
    return memory;
}

// A glyph cache in a 512 texel wide 4-bit texture: fixed-size cells, least-recently-used eviction.
class GlyphAtlas {
public:
    struct Cell {
        uint32_t key = 0;
        int16_t u = 0, v = 0;
        uint8_t advance = 0, width = 0, height = 0;
        unsigned lastUse = 0;
    };
    GlyphAtlas() = default;
    GlyphAtlas(const GlyphAtlas&) = delete;
    GlyphAtlas& operator=(const GlyphAtlas&) = delete;
    ~GlyphAtlas() { release(); }

    bool ensure(int cellWidth, int cellHeight, int columns, int rows) {
        if (memory_) return true;
        cellWidth_ = cellWidth; cellHeight_ = cellHeight; columns_ = columns;
        memory_ = allocateAtlasMemory(static_cast<size_t>(kPitch) * (rows * cellHeight + 8));
        if (!memory_) return false;
        const size_t total = static_cast<size_t>(columns) * rows;
        cells_.assign(total, Cell{});
        size_t cap = 256;
        while (cap < total * 2) cap <<= 1;
        tableKeys_.assign(cap, 0u);
        tableSlots_.assign(cap, -1);
        used_ = 0;
        return true;
    }
    void release() {
        std::free(memory_);
        memory_ = nullptr;
        cells_.clear();
        cells_.shrink_to_fit();
        std::vector<uint32_t>{}.swap(tableKeys_);
        std::vector<int16_t>{}.swap(tableSlots_);
        used_ = 0;
    }
    TexState tex(bool linear = false) const { return {TexKind::Glyph4, memory_, 512, 512, linear}; }

    Cell* find(uint32_t key, unsigned epoch) {
        if (tableKeys_.empty()) return nullptr;
        const size_t mask = tableKeys_.size() - 1;
        for (size_t idx = ((key * 2654435761u) >> 16) & mask;; idx = (idx + 1) & mask) {
            const int16_t slot = tableSlots_[idx];
            if (slot < 0) return nullptr;
            if (tableKeys_[idx] == key) {
                Cell& cell = cells_[static_cast<size_t>(slot)];
                cell.lastUse = epoch;
                return &cell;
            }
        }
    }

    // `alpha` holds width*height 4-bit coverage values, two per byte, low nibble first, rows packed
    // back to back. Returns null when every cell was used in the current epoch.
    Cell* insert(uint32_t key, unsigned epoch, uint8_t advance, uint8_t width, uint8_t height, const unsigned char* alpha) {
        size_t slot;
        bool evicted = false;
        if (used_ < cells_.size()) {
            slot = used_++;
        } else {
            slot = cells_.size();
            unsigned oldest = ~0u;
            for (size_t i = 0; i < cells_.size(); ++i)
                if (cells_[i].lastUse != epoch && cells_[i].lastUse < oldest) { oldest = cells_[i].lastUse; slot = i; }
            if (slot == cells_.size()) return nullptr;
            evicted = true;
        }
        Cell& cell = cells_[slot];
        cell.key = key;
        cell.u = static_cast<int16_t>((static_cast<int>(slot) % columns_) * cellWidth_);
        cell.v = static_cast<int16_t>((static_cast<int>(slot) / columns_) * cellHeight_);
        cell.advance = advance;
        cell.width = static_cast<uint8_t>(std::min<int>(width, cellWidth_));
        cell.height = static_cast<uint8_t>(std::min<int>(height, cellHeight_));
        cell.lastUse = epoch;
        if (evicted) {
            std::fill(tableKeys_.begin(), tableKeys_.end(), 0u);
            std::fill(tableSlots_.begin(), tableSlots_.end(), int16_t{-1});
            for (size_t i = 0; i < used_; ++i) tablePut(cells_[i].key, static_cast<int16_t>(i));
        } else {
            tablePut(key, static_cast<int16_t>(slot));
        }
        write(cell, width, alpha);
        return &cell;
    }

private:
    static constexpr int kPitch = 256;  // bytes per texture row: 512 texels at 4 bits
    void tablePut(uint32_t key, int16_t slot) {
        const size_t mask = tableKeys_.size() - 1;
        for (size_t idx = ((key * 2654435761u) >> 16) & mask;; idx = (idx + 1) & mask) {
            if (tableSlots_[idx] < 0 || tableKeys_[idx] == key) {
                tableKeys_[idx] = key;
                tableSlots_[idx] = slot;
                return;
            }
        }
    }
    void write(const Cell& cell, int sourceWidth, const unsigned char* alpha) {
        uint8_t* base = uncachedAlias(memory_) + static_cast<size_t>(cell.v) * kPitch + cell.u / 2;
        unsigned char row[24];
        for (int y = 0; y < cellHeight_; ++y) {
            std::memset(row, 0, sizeof(row));
            if (alpha && y < cell.height)
                for (int x = 0; x < cell.width; ++x) {
                    const int index = y * sourceWidth + x;
                    row[x >> 1] |= static_cast<unsigned char>(((alpha[index >> 1] >> ((index & 1) * 4)) & 15) << ((x & 1) * 4));
                }
            std::memcpy(base + static_cast<size_t>(y) * kPitch, row, static_cast<size_t>(cellWidth_ / 2));
        }
    }
    uint8_t* memory_ = nullptr;
    std::vector<Cell> cells_;
    std::vector<uint32_t> tableKeys_;
    std::vector<int16_t> tableSlots_;
    size_t used_ = 0;
    int cellWidth_ = 0, cellHeight_ = 0, columns_ = 0;
};

// Small fixed bitmaps (icons) packed in rows ("shelves") of one texture. Entries are never evicted;
// when the texture is full everything is dropped at a barrier and rebuilt on demand.
struct SpriteRef { int u = 0, v = 0, w = 0, h = 0; };

class ShelfAtlas {
public:
    ShelfAtlas() = default;
    ShelfAtlas(const ShelfAtlas&) = delete;
    ShelfAtlas& operator=(const ShelfAtlas&) = delete;
    ~ShelfAtlas() { release(); }

    bool ensure(int width, int height, int bytesPerPixel) {
        if (memory_) return true;
        width_ = width; height_ = height; bpp_ = bytesPerPixel;
        memory_ = allocateAtlasMemory(static_cast<size_t>(width) * height * bytesPerPixel);
        reset();
        return memory_ != nullptr;
    }
    void release() {
        std::free(memory_);
        memory_ = nullptr;
        index_.clear();
    }
    void reset() { curX_ = curY_ = rowHeight_ = 0; index_.clear(); }
    TexState tex(TexKind kind, bool linear = false) const { return {kind, memory_, width_, height_, linear}; }

    const SpriteRef* find(uint32_t key) const {
        const auto found = index_.find(key);
        return found == index_.end() ? nullptr : &found->second;
    }
    // Returns null when the bitmap does not fit even in an empty atlas.
    const SpriteRef* insert(uint32_t key, int w, int h, const uint8_t* data) {
        if (!memory_ || w > width_ || h > height_) return nullptr;
        if (curX_ + w > width_) { curX_ = 0; curY_ += rowHeight_; rowHeight_ = 0; }
        if (curY_ + h > height_) {
            geBarrier();  // nothing queued may still refer to the old entries
            reset();
        }
        SpriteRef ref{curX_, curY_, w, h};
        uint8_t* base = uncachedAlias(memory_);
        for (int y = 0; y < h; ++y)
            std::memcpy(base + (static_cast<size_t>(curY_ + y) * width_ + curX_) * bpp_, data + static_cast<size_t>(y) * w * bpp_,
                        static_cast<size_t>(w) * bpp_);
        curX_ += w;
        rowHeight_ = std::max(rowHeight_, h);
        return &(index_[key] = ref);
    }

private:
    uint8_t* memory_ = nullptr;
    std::unordered_map<uint32_t, SpriteRef> index_;
    int width_ = 0, height_ = 0, bpp_ = 1, curX_ = 0, curY_ = 0, rowHeight_ = 0;
};

GlyphAtlas bodyAtlas;   // 12/14/16 px text: 20x20 cells, 625 glyphs
GlyphAtlas titleAtlas;  // 32 px title font: 36x44 cells, 126 glyphs (the font has 117)
ShelfAtlas maskAtlas;   // alpha masks (icons): 256x256, 8 bits
ShelfAtlas colorAtlas;  // coloured icons: 128x64, 4444

// Frees the atlases (the next draw rebuilds them). Called between frames, with the GE idle.
void releaseRenderResources() {
    pendingCount = 0;
    pendingTex = TexState{};
    bodyAtlas.release();
    titleAtlas.release();
    maskAtlas.release();
    colorAtlas.release();
}

const GlyphAtlas::Cell* bodyCell(uint32_t codepoint, int size) {
    if (!bodyAtlas.ensure(20, 20, 25, 25)) return nullptr;
    const uint32_t key = (codepoint << 8) | static_cast<uint32_t>(size);
    if (const auto* cell = bodyAtlas.find(key, renderEpoch)) return cell;
    BitmapGlyph glyph;
    if (!bitmapGlyphCopy(codepoint, size, glyph)) return nullptr;
#ifdef BILI_UI_FRAME_STATS
    ++statGlyphMisses;
#endif
    auto* cell = bodyAtlas.insert(key, renderEpoch, glyph.advance, glyph.width, glyph.height, glyph.alpha);
    if (!cell) {
        geBarrier();  // every cell was drawn this epoch: let the GE finish, then recycle
        cell = bodyAtlas.insert(key, renderEpoch, glyph.advance, glyph.width, glyph.height, glyph.alpha);
    }
    return cell;
}

const GlyphAtlas::Cell* titleCell(uint32_t codepoint) {
    if (!titleAtlas.ensure(36, 44, 14, 9)) return nullptr;
    if (const auto* cell = titleAtlas.find(codepoint, renderEpoch)) return cell;
    const TitleGlyph* glyph = titleGlyph(codepoint);
    if (!glyph) return nullptr;
    auto* cell = titleAtlas.insert(codepoint, renderEpoch, glyph->advance, glyph->width, glyph->height, glyph->alpha);
    if (!cell) {
        geBarrier();
        cell = titleAtlas.insert(codepoint, renderEpoch, glyph->advance, glyph->width, glyph->height, glyph->alpha);
    }
    return cell;
}

const GlyphAtlas::Cell* lyricCell(uint32_t codepoint) {
    if (!titleAtlas.ensure(36, 44, 14, 9)) return nullptr;
    const uint32_t key = codepoint | 0x80000000u;  // share the large glyph atlas with page titles
    if (const auto* cell = titleAtlas.find(key, renderEpoch)) return cell;
    const LyricGlyph* glyph = lyricGlyph(codepoint);
    if (!glyph) return nullptr;
    auto* cell = titleAtlas.insert(key, renderEpoch, glyph->advance, glyph->width, glyph->height, glyph->alpha);
    if (!cell) {
        geBarrier();
        cell = titleAtlas.insert(key, renderEpoch, glyph->advance, glyph->width, glyph->height, glyph->alpha);
    }
    return cell;
}

void drawGlyphCell(const TexState& tex, const GlyphAtlas::Cell& cell, int x, int y, int scale, uint32_t color,
                   int clipLeft, int clipTop, int clipRight, int clipBottom) {
    if (!cell.width || !cell.height) return;
    geSprite(tex, x, y, cell.width * scale, cell.height * scale, cell.u, cell.v, cell.width, cell.height, color,
             clipLeft, clipTop, clipRight, clipBottom);
}

const SpriteRef* maskSprite(uint32_t key) {
    return maskAtlas.ensure(256, 256, 1) ? maskAtlas.find(key) : nullptr;
}
const SpriteRef* addMaskSprite(uint32_t key, int w, int h, const uint8_t* alpha) {
    return maskAtlas.ensure(256, 256, 1) ? maskAtlas.insert(key, w, h, alpha) : nullptr;
}

// Draws a cached alpha mask 1:1, tinted with `shade`.
void drawMask(const SpriteRef& ref, int x, int y, uint32_t shade) {
    geSprite(maskAtlas.tex(TexKind::Mask8), x, y, ref.w, ref.h, ref.u, ref.v, shade | 0xff000000u);
}

void drawMaskScaled(const SpriteRef& ref, int x, int y, int w, int h, uint32_t shade) {
    if (w <= 0 || h <= 0 || (shade >> 24) == 0) return;
    geSprite(maskAtlas.tex(TexKind::Mask8, true), x, y, w, h, ref.u, ref.v, ref.w, ref.h, shade,
             0, 0, kWidth, kHeight);
}

void drawMaskClipped(const SpriteRef& ref, int x, int y, uint32_t shade, int clipTop, int clipBottom) {
    if (y >= clipBottom || y + ref.h <= clipTop) return;
    geSprite(maskAtlas.tex(TexKind::Mask8), x, y, ref.w, ref.h, ref.u, ref.v, shade,
             0, std::max(0, clipTop), kWidth, std::min(kHeight, clipBottom));
}

// Quarter-circle mask for one corner (0 TL, 1 TR, 2 BL, 3 BR).
const SpriteRef* cornerMask(int corner, int radius) {
    const uint32_t key = (3u << 28) | (static_cast<uint32_t>(corner) << 16) |
                         static_cast<uint32_t>(radius);
    if (const SpriteRef* ref = maskSprite(key)) return ref;
    std::vector<uint8_t> alpha(static_cast<size_t>(radius) * radius);
    const float cx = (corner & 1) ? 0.f : static_cast<float>(radius);
    const float cy = (corner & 2) ? 0.f : static_cast<float>(radius);
    for (int py = 0; py < radius; ++py) for (int px = 0; px < radius; ++px) {
        const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
        float inside = static_cast<float>(radius) - std::sqrt(dx * dx + dy * dy) + 0.5f;
        inside = inside < 0.f ? 0.f : inside > 1.f ? 1.f : inside;
        alpha[static_cast<size_t>(py) * radius + px] = static_cast<uint8_t>(255.f * inside);
    }
    return addMaskSprite(key, radius, radius, alpha.data());
}

void fillRoundedClipped(int x, int y, int w, int h, int r, uint32_t shade, int clipTop, int clipBottom) {
    if (w <= 0 || h <= 0 || y >= clipBottom || y + h <= clipTop) return;
    r = std::min(r, std::min(w, h) / 2);
    auto bar = [&](int bx, int by, int bw, int bh) {
        const int top = std::max(by, clipTop), bottom = std::min(by + bh, clipBottom);
        if (bw > 0 && bottom > top)
            geSprite(TexState{}, bx, top, bw, bottom - top, 0, 0, shade);
    };
    if (r < 2) { bar(x, y, w, h); return; }
    bar(x + r, y, w - 2 * r, h);
    bar(x, y + r, r, h - 2 * r);
    bar(x + w - r, y + r, r, h - 2 * r);
    const int xs[4] = {x, x + w - r, x, x + w - r}, ys[4] = {y, y, y + h - r, y + h - r};
    for (int corner = 0; corner < 4; ++corner)
        if (const SpriteRef* ref = cornerMask(corner, r))
            drawMaskClipped(*ref, xs[corner], ys[corner], shade, clipTop, clipBottom);
}

void fillRounded(int x, int y, int w, int h, int r, uint32_t shade) {
    fillRoundedClipped(x, y, w, h, r, shade, 0, kHeight);
}

void drawDisc(int cx, int cy, int r, uint32_t shade, int clipTop = 0, int clipBottom = kHeight) {
    if (cy + r <= clipTop || cy - r >= clipBottom) return;
    const uint32_t key = (4u << 28) | static_cast<uint32_t>(r);
    const SpriteRef* ref = maskSprite(key);
    if (!ref) {
        const int d = 2 * r;
        std::vector<uint8_t> alpha(static_cast<size_t>(d) * d);
        for (int py = 0; py < d; ++py) for (int px = 0; px < d; ++px) {
            const float dx = px + 0.5f - r, dy = py + 0.5f - r;
            float inside = static_cast<float>(r) - std::sqrt(dx * dx + dy * dy) + 0.5f;
            inside = inside < 0.f ? 0.f : inside > 1.f ? 1.f : inside;
            alpha[static_cast<size_t>(py) * d + px] = static_cast<uint8_t>(255.f * inside);
        }
        ref = addMaskSprite(key, d, d, alpha.data());
    }
    if (ref)
        geSprite(maskAtlas.tex(TexKind::Mask8), cx - r, cy - r, ref->w, ref->h, ref->u, ref->v, shade | 0xff000000u,
                 0, std::max(0, clipTop), kWidth, std::min(kHeight, clipBottom));
}

int shellRadius(int r) {
    if (shellTheme == ShellTheme::Aero) return std::min(r, 3);
    if (shellTheme == ShellTheme::AppleHig) return std::min(r * 2, 10);
    return std::min(r, 4);
}

void drawOutlineClipped(int x, int y, int w, int h, int t, uint32_t shade, int clipTop, int clipBottom) {
    if (w <= 0 || h <= 0 || t <= 0 || y >= clipBottom || y + h <= clipTop) return;
    auto band = [&](int bx, int by, int bw, int bh) {
        const int top = std::max(by, clipTop), bottom = std::min(by + bh, clipBottom);
        if (bw > 0 && bottom > top) geSprite(TexState{}, bx, top, bw, bottom - top, 0, 0, shade);
    };
    band(x, y, w, t);
    band(x, y + h - t, w, t);
    band(x, y + t, t, std::max(0, h - 2 * t));
    band(x + w - t, y + t, t, std::max(0, h - 2 * t));
}

void drawAeroGlassBar(int x, int y, int w, int h, uint32_t topShade, uint32_t bottomShade,
                      int clipTop = 0, int clipBottom = kHeight) {
    if (w <= 0 || h <= 0 || y >= clipBottom || y + h <= clipTop) return;
    const int half = h / 2;
    auto band = [&](int by, int bh, uint32_t shade) {
        const int top = std::max(by, clipTop), bottom = std::min(by + bh, clipBottom);
        if (bottom > top) geSprite(TexState{}, x, top, w, bottom - top, 0, 0, shade);
    };
    band(y, half, topShade);
    band(y + half, h - half, bottomShade);
    if (y >= clipTop && y < clipBottom)
        geSprite(TexState{}, x, y, w, 1, 0, 0, kMatGlassHighlight);
}

// Soft downward elevation shadow under App Bars & cards (suppressed for HIG flat layers).
void drawMaterialShadowDown(int x, int y, int w) {
    if (shellTheme == ShellTheme::AppleHig) return;
    geSprite(TexState{}, x, y, w, 1, 0, 0, kMatShadowStrong);
    geSprite(TexState{}, x, y + 1, w, 1, 0, 0, kMatShadow);
    geSprite(TexState{}, x, y + 2, w, 1, 0, 0, (kMatShadow & 0x00ffffffu) | (((kMatShadow >> 24) / 3) << 24));
}

// Elevated / layered card per active shell theme.
void drawMaterialCardLift(int x, int y, int w, int h, int r, float lift, int clipTop = 0, int clipBottom = kHeight) {
    if (y >= clipBottom || y + h <= clipTop) return;
    const int rad = shellRadius(r);
    if (shellTheme == ShellTheme::AppleHig) {
        const uint32_t fill = lift > 0.f ? mixColor(kPanel, kMatPrimaryContainer, lift) : kPanel;
        const uint32_t border = lift > 0.25f ? mixColor(kMatOutline, kMatFocusRing, lift) : kMatOutline;
        if (lift >= 0.5f)
            fillRoundedClipped(x, y + 1, w, h + 1, rad, kMatShadow, clipTop, clipBottom);
        fillRoundedClipped(x, y, w, h, rad, border, clipTop, clipBottom);
        fillRoundedClipped(x + 1, y + 1, w - 2, h - 2, std::max(2, rad - 1), fill, clipTop, clipBottom);
        return;
    }
    if (shellTheme == ShellTheme::Aero) {
        if (lift > 0.f) {
            fillRoundedClipped(x - 1, y + 2, w + 2, h + 2, rad, mixColor(kMatShadow, kMatShadowStrong, lift), clipTop, clipBottom);
            const uint32_t border = mixColor(kMatOutline, kMatFocusRing, lift);
            const uint32_t topGlow = mixColor(kPanel, kMatAppBar, lift * 0.85f);
            const uint32_t botGlow = mixColor(kPanel, kMatPrimaryContainer, lift);
            fillRoundedClipped(x, y, w, h, rad, border, clipTop, clipBottom);
            fillRoundedClipped(x + 1, y + 1, w - 2, h - 2, std::max(2, rad - 1), botGlow, clipTop, clipBottom);
            drawAeroGlassBar(x + 1, y + 1, std::max(0, w - 2), std::max(2, h / 3),
                             topGlow | 0xff000000u, botGlow | 0xff000000u, clipTop, clipBottom);
        } else {
            fillRoundedClipped(x, y + 1, w, h, rad, kMatShadow, clipTop, clipBottom);
            fillRoundedClipped(x, y, w, h, rad, kLine, clipTop, clipBottom);
            fillRoundedClipped(x + 1, y + 1, w - 2, h - 2, std::max(2, rad - 1), kPanel, clipTop, clipBottom);
        }
        return;
    }
    if (lift > 0.f && lift < 1.f) {
        const uint32_t clear = kMatShadow & 0x00ffffffu;
        fillRoundedClipped(x - 1, y + 2, w + 2, h + 3, rad + 1, mixColor(clear, kMatShadow, lift), clipTop, clipBottom);
        fillRoundedClipped(x, y + 1, w, h + 1 + static_cast<int>(lift + 0.5f), rad,
                           mixColor(kMatShadow, kMatShadowStrong, lift), clipTop, clipBottom);
        fillRoundedClipped(x, y, w, h, rad, mixColor(kPanel, kMatPrimaryContainer, lift), clipTop, clipBottom);
        return;
    }
    const bool selected = lift >= 1.f;
    // Resting cards sit at 1dp. The focused card rises to 8dp and takes the 12% primary
    // activated layer; M2 marks state with elevation and overlays, not coloured outlines.
    if (selected) {
        fillRoundedClipped(x - 1, y + 2, w + 2, h + 3, rad + 1, kMatShadow, clipTop, clipBottom);
        fillRoundedClipped(x, y + 1, w, h + 2, rad, kMatShadowStrong, clipTop, clipBottom);
        fillRoundedClipped(x, y, w, h, rad, kMatPrimaryContainer, clipTop, clipBottom);
    } else {
        fillRoundedClipped(x, y + 1, w, h, rad, kMatShadow, clipTop, clipBottom);
        fillRoundedClipped(x, y, w, h, rad, kPanel, clipTop, clipBottom);
    }
}
void drawMaterialCard(int x, int y, int w, int h, int r, bool selected, int clipTop = 0, int clipBottom = kHeight) {
    drawMaterialCardLift(x, y, w, h, r, selected ? 1.f : 0.f, clipTop, clipBottom);
}

void drawMaterialOutlinedRect(int x, int y, int w, int h, int r, uint32_t border, uint32_t fill,
                              int clipTop = 0, int clipBottom = kHeight) {
    const int rad = shellRadius(r);
    if (rad < 2) {
        fillRoundedClipped(x, y, w, h, 0, fill, clipTop, clipBottom);
        drawOutlineClipped(x, y, w, h, 1, border, clipTop, clipBottom);
        return;
    }
    fillRoundedClipped(x, y, w, h, rad, border, clipTop, clipBottom);
    fillRoundedClipped(x + 1, y + 1, w - 2, h - 2, std::max(2, rad - 1), fill, clipTop, clipBottom);
}

// Persistent chrome of the current frame (rail, app bar, tab bar) stays put during fade-through.
int materialChromeLeft = 0, materialChromeBottom = 0;
void drawMaterialAppBar(int x, int w, int h, uint32_t shade) {
    materialChromeLeft = std::max(materialChromeLeft, x);
    materialChromeBottom = std::max(materialChromeBottom, h + 3);
    if (shellTheme == ShellTheme::Aero) {
        drawAeroGlassBar(x, 0, w, h, kMatAppBar | 0xff000000u, kMatAppBarBottom | 0xff000000u);
        geSprite(TexState{}, x, h - 1, w, 1, 0, 0, kMatOutline | 0xff000000u);
        drawMaterialShadowDown(x, h, w);
        return;
    }
    geSprite(TexState{}, x, 0, w, h, 0, 0, shade | 0xff000000u);
    if (shellTheme == ShellTheme::AppleHig) {
        geSprite(TexState{}, x, h - 1, w, 1, 0, 0, kLine | 0xff000000u);
        return;
    }
    drawMaterialShadowDown(x, h, w);
}

// Draws a controller button icon (private-use codepoint) at the text position (x, y) for a text
// `size`. The mask is rendered once per icon and size, then tinted with the text colour.
void drawButtonIcon(uint32_t cp, int size, int x, int y, uint32_t shade, int clipLeft, int clipTop,
                    int clipRight, int clipBottom) {
    const uint32_t key = (5u << 28) | ((cp - pspapp::kButtonIconFirst) << 8) | static_cast<uint32_t>(size);
    const SpriteRef* ref = maskSprite(key);
    if (!ref) {
        static uint8_t alpha[pspapp::kButtonIconMaxWidth * pspapp::kButtonIconMaxHeight];
        if (!pspapp::renderButtonIcon(cp, size, alpha, bitmapLabelFont())) return;
        ref = addMaskSprite(key, bitmapIconWidth(cp, size), pspapp::buttonIconHeight(size), alpha);
    }
    if (ref)
        geSprite(maskAtlas.tex(TexKind::Mask8), x, y, ref->w, ref->h, ref->u, ref->v, shade | 0xff000000u,
                 clipLeft, clipTop, clipRight, clipBottom);
}

// Official wiliwili/Bilibili 14x14 monochrome icons (0=Like, 1=Coin, 2=Collection)
// rasterized from pinned wiliwili SVGs in client/assets/detail_icons.generated.hpp.
void drawDetailVectorIcon(int kind, int x, int y, uint32_t tint, float scale = 1.0f) {
    if (kind < 0 || kind > 2) return;
    const uint32_t key = (6u << 28) | static_cast<uint32_t>(kind);
    const SpriteRef* ref = maskSprite(key);
    if (!ref) {
        ref = addMaskSprite(key, detail_icons::kSize, detail_icons::kSize, detail_icons::alpha[kind]);
    }
    if (!ref) return;
    if (std::fabs(scale - 1.0f) < 0.01f) {
        drawMask(*ref, x, y, tint);
        return;
    }
    const int dw = std::max(4, static_cast<int>(std::lround(ref->w * scale)));
    const int dh = std::max(4, static_cast<int>(std::lround(ref->h * scale)));
    const int dx = x + (ref->w - dw) / 2;
    const int dy = y + (ref->h - dh) / 2;
    geSprite(maskAtlas.tex(TexKind::Mask8, true), dx, dy, dw, dh, ref->u, ref->v, ref->w, ref->h,
             tint | 0xff000000u, 0, 0, kWidth, kHeight);
}

// Smooth GPU hollow shockwave ring strictly clipped to (clipX, clipY, clipW, clipH).
void drawClippedShockwaveRing(float cx, float cy, float radius, float thickness, uint32_t rgba,
                              int clipX, int clipY, int clipW, int clipH) {
    if (radius <= 0.5f || thickness <= 0.1f || (rgba >> 24) == 0) return;
    geEmit();
    sceGuScissor(std::max(0, clipX), std::max(0, clipY),
                 std::min(kWidth, clipX + clipW), std::min(kHeight, clipY + clipH));
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    constexpr int kSegs = 28;
    struct RingVtx { uint32_t col; float x, y, z; };
    auto* v = static_cast<RingVtx*>(sceGuGetMemory((kSegs + 1) * 2 * sizeof(RingVtx)));
    const float rIn = std::max(0.0f, radius - thickness * 0.5f);
    const float rOut = radius + thickness * 0.5f;
    for (int i = 0; i <= kSegs; ++i) {
        const float a = static_cast<float>(i) * (6.2831853f / static_cast<float>(kSegs));
        const float ca = std::cos(a), sa = std::sin(a);
        v[i * 2]     = {rgba, cx + ca * rOut, cy + sa * rOut, 0.0f};
        v[i * 2 + 1] = {rgba, cx + ca * rIn,  cy + sa * rIn,  0.0f};
    }
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   (kSegs + 1) * 2, nullptr, v);
    sceGuScissor(0, 0, kWidth, kHeight);
    pendingTex = TexState{};
}

float detailTripleSpringScale(int holdPct, int pulsePct) {
    if (holdPct > 55) {
        const float u = static_cast<float>(holdPct - 55) / 45.0f;
        return 1.0f - 0.14f * u; // Subtle pre-compression before pop
    }
    if (pulsePct > 0) {
        const float t = static_cast<float>(100 - pulsePct) / 100.0f;
        if (t < 0.22f) {
            const float u = t / 0.22f;
            const float e = 1.0f - (1.0f - u) * (1.0f - u);
            return 0.86f + 0.48f * e; // Pop 0.86 -> 1.34
        }
        if (t < 0.46f) {
            const float u = (t - 0.22f) / 0.24f;
            return 1.34f - 0.42f * u; // Rebound 1.34 -> 0.92
        }
        if (t < 0.72f) {
            const float u = (t - 0.46f) / 0.26f;
            return 0.92f + 0.14f * u; // Settle 0.92 -> 1.06
        }
        const float u = (t - 0.72f) / 0.28f;
        return 1.06f - 0.06f * u; // Rest 1.06 -> 1.00
    }
    return 1.0f;
}

// The sidebar icons are 22x22 ARGB4444 bitmaps. They are scaled to `size` once, with the same
// nearest-neighbour mapping the CPU renderer used, and cached either as an alpha mask (tinted when
// drawn) or as a 4444 colour bitmap.
void drawSidebarIcon(int icon, int x, int y, int size, bool tinted, uint32_t tint) {
    if (icon < 0 || icon >= 5) return;
    const uint32_t key = (1u << 28) | (static_cast<uint32_t>(icon) << 8) | static_cast<uint32_t>(size);
    if (tinted) {
        const SpriteRef* ref = maskSprite(key);
        if (!ref) {
            std::vector<uint8_t> alpha(static_cast<size_t>(size) * size);
            for (int yy = 0; yy < size; ++yy)
                for (int xx = 0; xx < size; ++xx)
                    alpha[static_cast<size_t>(yy) * size + xx] =
                        static_cast<uint8_t>(((sidebarPixels[icon][(yy * 22 / size) * 22 + xx * 22 / size] >> 12) & 15) * 17);
            ref = addMaskSprite(key, size, size, alpha.data());
        }
        if (ref) drawMask(*ref, x, y, tint);
        return;
    }
    if (!colorAtlas.ensure(128, 64, 2)) return;
    const SpriteRef* ref = colorAtlas.find(key);
    if (!ref) {
        std::vector<uint16_t> pixels(static_cast<size_t>(size) * size);
        for (int yy = 0; yy < size; ++yy)
            for (int xx = 0; xx < size; ++xx) {
                const unsigned p = sidebarPixels[icon][(yy * 22 / size) * 22 + xx * 22 / size];  // A R G B
                pixels[static_cast<size_t>(yy) * size + xx] =
                    static_cast<uint16_t>((p & 0xf000) | ((p & 0x000f) << 8) | (p & 0x00f0) | ((p >> 8) & 0x000f));  // A B G R
            }
        ref = colorAtlas.insert(key, size, size, reinterpret_cast<const uint8_t*>(pixels.data()));
    }
    if (ref) geSprite(colorAtlas.tex(TexKind::Color4444), x, y, ref->w, ref->h, ref->u, ref->v, 0xffffffffu);
}

void fillRect(int x, int y, int width, int height, uint32_t shade) {
    geSprite(TexState{}, x, y, width, height, 0, 0, shade | 0xff000000u);
}

void beginFrame() {
    // Wait for the previous NEXTFRAME swap to latch in display hardware on VBlank
    // before GU_DIRECT writes into the other buffer: zero tearing and zero software
    // VBlank wakeup jitter. (In TV-out mode UI draws into an offscreen surface, so
    // presentUiSurface() guards the TV scanout pages instead.)
    if (uiTvMode == WILI_TV_OUT_OFF && hasSwapped && sceDisplayGetVcount() == lastSwapVcount)
        sceDisplayWaitVblankStart();
    frameAnimating = false;
    ++coverFrame;
    ++renderEpoch;
    pendingCount = 0;
    pendingTex = TexState{};
    listUsed = 0;
    sceGuStart(GU_DIRECT, commands);
    geResetState();
}

void presentFrame() {
    geEndList();
#ifdef BILI_UI_FRAME_STATS
    const uint64_t start = sceKernelGetSystemTimeWide();
#endif
    sceGuSync(0, 0);
#ifdef BILI_UI_FRAME_STATS
    statGeWaitUs += sceKernelGetSystemTimeWide() - start;
#endif
    presentUiSurface();
}

int fontSize(float scale) { return scale >= 0.8f ? 16 : scale >= 0.6f ? bodySize : 12; }

// Blends d towards s; a is 0..256.
uint32_t shadeMix(uint32_t d, uint32_t s, unsigned a) {
    const uint32_t rb = ((((d & 0x00ff00ffu) * (256 - a)) + ((s & 0x00ff00ffu) * a)) >> 8) & 0x00ff00ffu;
    const uint32_t g = ((((d & 0x0000ff00u) * (256 - a)) + ((s & 0x0000ff00u) * a)) >> 8) & 0x0000ff00u;
    return 0xff000000u | rb | g;
}

void drawText(int x, int y, float scale, uint32_t shade, std::string_view text, int maxWidth,
              bool centered = false, int clipTop = 0, int clipBottom = kHeight) {
    const int size = fontSize(scale);
    const int right = std::min(kWidth, x + maxWidth);
    if (centered) x += std::max(0, (maxWidth - bitmapMeasure(text, size)) / 2);
    const int top = std::max(0, clipTop), bottom = std::min(kHeight, clipBottom);
    const uint32_t solid = (shade & 0xff000000u) ? shade : (shade | 0xff000000u);
    for (size_t pos = 0; pos < text.size();) {
        const uint32_t cp = bitmapNext(text, pos);
        if (pspapp::isButtonIcon(cp)) {
            const int advance = bitmapIconWidth(cp, size) + 2;
            if (x + advance > right) break;
            drawButtonIcon(cp, size, x, y, shade, 0, top, right, bottom);
            x += advance;
            continue;
        }
        const auto* cell = bodyCell(cp, size);
        if (!cell) continue;
        if (x + cell->advance > right) break;
        drawGlyphCell(bodyAtlas.tex(), *cell, x, y, 1, solid, 0, top, right, bottom);
        x += cell->advance;
    }
}

std::vector<std::string> textLines(std::string_view text, int size, int maxWidth) {
    std::vector<std::string> lines;
    int used = 0;
    std::string line;
    for (size_t pos = 0; pos < text.size();) {
        const size_t start = pos;
        const uint32_t cp = bitmapNext(text, pos);
        const int advance = bitmapAdvance(cp, size);
        if (cp == '\n' || used + advance > maxWidth) {
            lines.push_back(line);
            line.clear(); used = 0;
        }
        if (cp != '\n') { line.append(text, start, pos - start); used += advance; }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

int drawWrapped(int x, int y, float scale, uint32_t shade, std::string_view text, int maxWidth,
                int maxLines, int lineHeight, int clipTop = 0, int clipBottom = kHeight) {
    const auto lines = textLines(text, fontSize(scale), maxWidth);
    lineHeight = std::max(lineHeight, fontSize(scale) + 4);
    const int count = std::min(maxLines, static_cast<int>(lines.size()));
    for (int i = 0; i < count; ++i)
        drawText(x, y + i * lineHeight, scale, shade, lines[i], maxWidth, false, clipTop, clipBottom);
    return count;
}

std::string formatDuration(int seconds) {
    if (seconds < 0) seconds = 0;
    char text[24]{};
    if (seconds >= 3600)
        std::snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, (seconds / 60) % 60, seconds % 60);
    else
        std::snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

std::string formatCount(uint64_t value) {
    char text[32]{};
    if (value >= 100000000ULL)
        std::snprintf(text, sizeof(text), "%.1f亿", static_cast<double>(value) / 100000000.0);
    else if (value >= 10000ULL)
        std::snprintf(text, sizeof(text), "%.1f万", static_cast<double>(value) / 10000.0);
    else
        std::snprintf(text, sizeof(text), "%llu", static_cast<unsigned long long>(value));
    return text;
}

std::string formatRelativeAge(int64_t pubdate) {
    if (pubdate <= 0) return {};
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    if (now <= pubdate) return "刚刚";
    const int64_t diff = now - pubdate;
    if (diff < 3600) return std::to_string(std::max<int64_t>(1, diff / 60)) + "分钟前";
    if (diff < 86400) return std::to_string(diff / 3600) + "小时前";
    if (diff < 172800) return "昨天";
    if (diff < 86400 * 30) return std::to_string(diff / 86400) + "天前";
    if (diff < 86400 * 365) return std::to_string(diff / (86400 * 30)) + "个月前";
    return std::to_string(diff / (86400 * 365)) + "年前";
}

bool isCompactPlanBHome(const pspapp::App& app) {
    return app.preferences().shellLayout() && !app.utilityPage() &&
           app.screen() == pspapp::Screen::Home &&
           app.tab() != pspapp::Tab::Mine && app.tab() != pspapp::Tab::Search;
}

// Decodes a JPEG from an in-memory buffer, scaling it (nearest neighbour after libjpeg's DCT
// scaling) to outputWidth x outputHeight, or to fit the detail image area when fitWidth/fitHeight
// are given.
template <class Prepare, class Put>
bool decodeJpegMem(const unsigned char* data, size_t size, int* fitWidth, int* fitHeight,
                   int outputWidth, int outputHeight, Prepare prepare, Put put) {
    if (!data || size < 64) return false;
    jpeg_decompress_struct decoder{};
    JpegFailure failure{};
    decoder.err = jpeg_std_error(&failure.base);
    failure.base.error_exit = jpegFailure;
    if (setjmp(failure.jump)) {
        jpeg_destroy_decompress(&decoder);
        return false;
    }
    jpeg_create_decompress(&decoder);
    jpeg_mem_src(&decoder, data, static_cast<unsigned long>(size));
    jpeg_read_header(&decoder, TRUE);
    if (decoder.image_width > 2048 || decoder.image_height > 2048) {
        jpeg_destroy_decompress(&decoder);
        return false;
    }
    if (fitWidth && fitHeight) {
        outputWidth = 456;
        outputHeight = std::max(1, static_cast<int>(decoder.image_height * 456 / decoder.image_width));
        if (outputHeight > 215) {
            outputHeight = 215;
            outputWidth = std::max(1, static_cast<int>(decoder.image_width * 215 / decoder.image_height));
        }
        *fitWidth = outputWidth; *fitHeight = outputHeight;
    }
    while (decoder.image_width / (decoder.scale_denom * 2) >= static_cast<JDIMENSION>(outputWidth) && decoder.scale_denom < 8)
        decoder.scale_denom *= 2;
    decoder.out_color_space = JCS_RGB;
    jpeg_start_decompress(&decoder);
    JSAMPARRAY row = (*decoder.mem->alloc_sarray)(reinterpret_cast<j_common_ptr>(&decoder), JPOOL_IMAGE,
                                                  decoder.output_width * 3, 1);
    if (!prepare(outputWidth, outputHeight)) {
        jpeg_abort_decompress(&decoder);
        jpeg_destroy_decompress(&decoder);
        return false;
    }
    int destinationRow = 0;
    while (decoder.output_scanline < decoder.output_height) {
        const unsigned sourceRow = decoder.output_scanline;
        jpeg_read_scanlines(&decoder, row, 1);
        while (destinationRow < outputHeight &&
               static_cast<unsigned>(destinationRow * decoder.output_height / outputHeight) == sourceRow) {
            for (int x = 0; x < outputWidth; ++x) {
                const unsigned sourceX = static_cast<unsigned>(x * decoder.output_width / outputWidth);
                put(x, destinationRow, row[0][sourceX * 3], row[0][sourceX * 3 + 1], row[0][sourceX * 3 + 2]);
            }
            ++destinationRow;
        }
    }
    jpeg_finish_decompress(&decoder);
    jpeg_destroy_decompress(&decoder);
    return destinationRow == outputHeight;
}

// Cover textures: 5650 in the PSP's hardware order (red in the low bits), the layout the GE samples
// with GU_PSM_5650. The buffer is 16-byte aligned and its row pitch is the power-of-two texture width
// the GE needs; two spare rows keep the texture cache from reading past the allocation.
struct CoverTexture {
    TextureBuffer buffer;
    int texWidth = 0, texHeight = 0;  // power-of-two sizes declared to the GE
};

constexpr int texturePow2(int value) {
    int size = 8;
    while (size < value) size <<= 1;
    return size;
}

constexpr uint16_t pack565(unsigned r, unsigned g, unsigned b) {
    return static_cast<uint16_t>(((b >> 3) << 11) | ((g >> 2) << 5) | (r >> 3));
}

// The image shown on a feed image page (a 5650 texture, fitted to the content area).
std::string imageKey;
unsigned imageGeneration = 0;
CoverTexture imageTexture;
int imageWidth = 0, imageHeight = 0;

bool decodeCoverBytes(const unsigned char* data, size_t size, int width, int height, CoverTexture& out,
                      int* fitWidth = nullptr, int* fitHeight = nullptr) {
    return decodeJpegMem(
        data, size, fitWidth, fitHeight, width, height,
        [&](int w, int h) {
            out.texWidth = texturePow2(w);
            out.texHeight = texturePow2(h);
            const size_t bytes = static_cast<size_t>(out.texWidth) * (h + 2) * sizeof(uint16_t);
            if (out.texWidth > 512 || out.texHeight > 512 || !out.buffer.allocate(bytes)) return false;
            std::memset(out.buffer.data, 0, bytes);
            return true;
        },
        [&](int x, int y, unsigned r, unsigned g, unsigned b) {
            out.buffer.data[static_cast<size_t>(y) * out.texWidth + x] = pack565(r, g, b);
        });
}

bool decodeCoverKey(const std::string& key, int width, int height, CoverTexture& out,
                    int* fitWidth = nullptr, int* fitHeight = nullptr) {
    std::shared_ptr<const std::vector<uint8_t>> jpeg;
    if (pspapp::coverCacheGet(key, jpeg) && jpeg && !jpeg->empty())
        return decodeCoverBytes(jpeg->data(), jpeg->size(), width, height, out, fitWidth, fitHeight);
#ifdef BILI_UI_FIXTURE
    char path[256]{};
    std::snprintf(path, sizeof(path), "cache/%s.jpg", key.c_str());
    if (FILE* file = std::fopen(path, "rb")) {
        std::fseek(file, 0, SEEK_END);
        const long sz = std::ftell(file);
        if (sz > 64 && sz <= 320 * 1024) {
            std::fseek(file, 0, SEEK_SET);
            std::vector<uint8_t> buf(static_cast<size_t>(sz));
            const bool readOk = std::fread(buf.data(), 1, buf.size(), file) == buf.size();
            std::fclose(file);
            if (readOk) return decodeCoverBytes(buf.data(), buf.size(), width, height, out, fitWidth, fitHeight);
        } else {
            std::fclose(file);
        }
    }
#endif
    return false;
}

// Decoding a cover takes tens of milliseconds, so it runs on a worker below the UI thread's
// priority: a page of new covers shows placeholders and fills them in as each decode finishes,
// instead of stalling the frame that first asks for them.
struct CoverRequest {
    int slot;
    unsigned ticket;
    int width, height;
    std::string key;
};

std::vector<CoverRequest> coverPending;  // guarded by coverMutex
SceUID coverDecoder = -1, coverWake = -1;
bool coverDecoderQuit = false;           // guarded by coverMutex
constexpr unsigned kCoverStaleFrames = 30;

int coverDecoderMain(SceSize, void*) {
    for (;;) {
        sceKernelWaitSema(coverWake, 1, nullptr);
        for (;;) {
            CoverRequest request;
            {
                std::lock_guard<std::mutex> lock(coverMutex);
                if (coverDecoderQuit) return 0;
                if (coverPending.empty() || uiAnimating.load(std::memory_order_relaxed)) break;
                request = std::move(coverPending.front());
                coverPending.erase(coverPending.begin());
                CoverSlot& slot = covers[request.slot];
                if (slot.ticket != request.ticket) continue;  // evicted or reset while queued
                if (coverFrame - slot.lastUse > kCoverStaleFrames) {
                    // Scrolled away before the decode started: drop it, the next lookup requeues it.
                    slot = CoverSlot{};
                    continue;
                }
            }
            CoverTexture texture;
            bool ok = false;
            const uint64_t start = sceKernelGetSystemTimeWide();
            try {
                ok = decodeCoverKey(request.key, request.width, request.height, texture);
            } catch (...) {
                ok = false;
            }
            // The decoder wrote through the data cache; the GE reads memory directly.
            if (ok) sceKernelDcacheWritebackRange(texture.buffer.data, static_cast<unsigned>(texture.buffer.bytes));
            WLOG_D(WLC_UI, "cover decode key=%s size=%dx%d ok=%d us=%u", request.key.c_str(), request.width,
                   request.height, ok ? 1 : 0, static_cast<unsigned>(sceKernelGetSystemTimeWide() - start));
            std::lock_guard<std::mutex> lock(coverMutex);
            CoverSlot& slot = covers[request.slot];
            if (slot.ticket == request.ticket && slot.state == CoverState::Loading) {
                if (ok) {
                    slot.texture = std::move(texture.buffer);
                    slot.texWidth = texture.texWidth;
                    slot.texHeight = texture.texHeight;
                }
                slot.state = ok ? CoverState::Ready : CoverState::Failed;
            }
        }
    }
}

bool coverDecoderStart() {
    if (coverDecoder >= 0) return true;
    coverWake = sceKernelCreateSema("cover_decode", 0, 0, 64, nullptr);
    if (coverWake < 0) { coverWake = -1; return false; }
    {
        std::lock_guard<std::mutex> lock(coverMutex);
        coverDecoderQuit = false;
    }
    coverDecoder = sceKernelCreateThread("wilimini_cover_decode", coverDecoderMain, 0x26, 64 * 1024,
                                         PSP_THREAD_ATTR_USER, nullptr);
    if (coverDecoder < 0 || sceKernelStartThread(coverDecoder, 0, nullptr) < 0) {
        if (coverDecoder >= 0) sceKernelDeleteThread(coverDecoder);
        sceKernelDeleteSema(coverWake);
        coverDecoder = coverWake = -1;
        WLOG_W(WLC_UI, "cover decoder thread failed to start");
        return false;
    }
    return true;
}

// Stops the worker and drops queued work. An in-flight decode takes tens of milliseconds, so the
// wait is short; its result is discarded because every slot is reset by the callers.
void coverDecoderStop() {
    if (coverDecoder < 0) return;
    {
        std::lock_guard<std::mutex> lock(coverMutex);
        coverDecoderQuit = true;
        coverPending.clear();
    }
    sceKernelSignalSema(coverWake, 1);
    SceUInt timeout = 2 * 1000 * 1000;
    if (sceKernelWaitThreadEnd(coverDecoder, &timeout) < 0) {
        WLOG_W(WLC_UI, "cover decoder did not stop in time; terminating it");
        sceKernelTerminateDeleteThread(coverDecoder);
    } else {
        sceKernelDeleteThread(coverDecoder);
    }
    sceKernelDeleteSema(coverWake);
    coverDecoder = coverWake = -1;
}

// Returns the slot only once its pixels are decoded; otherwise requests the decode and returns null,
// which the caller draws as a placeholder.
CoverSlot* coverSlot(const std::string& bvid, int width = kCoverWidth, int height = kCoverHeight) {
    if (bvid.empty()) return nullptr;
    if (coverDecoder < 0 && !coverDecoderStart()) return nullptr;
    // Never wait on the decoder: if it holds the lock, show the placeholder for this frame.
    std::unique_lock<std::mutex> lock(coverMutex, std::try_to_lock);
    if (!lock.owns_lock()) {
#ifdef BILI_UI_FRAME_STATS
        ++statCoverLockMisses;
#endif
        return nullptr;
    }
    int victim = -1;
    for (int i = 0; i < kMaxCovers; ++i) {
        CoverSlot& slot = covers[i];
        if (slot.state != CoverState::Empty && slot.key == bvid && slot.width == width && slot.height == height) {
            slot.lastUse = coverFrame;
            return slot.state == CoverState::Ready && slot.texture.data ? &slot : nullptr;
        }
        if (slot.state == CoverState::Loading) continue;
        if (slot.state == CoverState::Empty) { if (victim < 0 || covers[victim].state != CoverState::Empty) victim = i; continue; }
        if (slot.lastUse == coverFrame) continue;  // drawn this frame: keep it
        if (victim < 0 || (covers[victim].state != CoverState::Empty && slot.lastUse < covers[victim].lastUse)) victim = i;
    }
    if (victim < 0) return nullptr;  // every slot is busy or on screen; ask again next frame
    if (frameAnimating || uiAnimating.load(std::memory_order_relaxed)) return nullptr;
#ifndef BILI_UI_FIXTURE
    if (!pspapp::coverCacheHas(bvid)) return nullptr;
#endif
    CoverSlot& slot = covers[victim];
    slot.texture = TextureBuffer{};  // free the old image before the decoder allocates the new one
    slot.key = bvid;
    slot.width = width;
    slot.height = height;
    slot.state = CoverState::Loading;
    slot.ticket = ++coverTicket;
    slot.lastUse = coverFrame;
    coverPending.push_back({victim, slot.ticket, width, height, bvid});
    sceKernelSignalSema(coverWake, 1);
    return nullptr;
}

void drawCover(const std::string& bvid, int x, int y, int width, int height, bool detailed = false,
               int clipTop = 0, int clipBottom = kHeight, uint32_t placeholder = 0, bool label = true) {
    CoverSlot* slot = showCovers ? coverSlot(bvid, width, height) : nullptr;
#ifdef BILI_UI_FRAME_STATS
    // Diagnostic: a cover shown as an image and then, within two frames, as a placeholder flickers.
    static std::unordered_map<std::string, unsigned> imageFrame;
    const std::string coverId = bvid + ':' + std::to_string(width) + 'x' + std::to_string(height);
    if (slot && slot->texture.data) {
        imageFrame[coverId] = coverFrame;
    } else if (showCovers) {
        const auto seen = imageFrame.find(coverId);
        if (seen != imageFrame.end() && coverFrame - seen->second <= 2 && coverFrame != seen->second) {
            WLOG_W(WLC_UI, "cover flicker key=%s frame=%u last_image=%u lock_misses=%u", bvid.c_str(),
                   coverFrame.load(), seen->second, statCoverLockMisses);
            imageFrame.erase(seen);
        }
    }
#endif
    if (!slot || !slot->texture.data) {
        const int top = std::max(y, clipTop);
        const int bottom = std::min(y + height, clipBottom);
        fillRect(x, top, width, bottom - top, placeholder ? placeholder : kPanelRaised);
        if (label)
            drawText(x + 8, y + height / 2 - 7, detailed ? 0.72f : 0.55f, kTextDim, "bilibili", width - 16,
                     false, clipTop, clipBottom);
        return;
    }
    // Opaque 1:1 sprite from the cover's 5650 texture; the GE expands it to the 8888 draw buffer.
    // The clip rows come from the list; the screen edges are trimmed by geSprite.
    geSprite(TexState{TexKind::Color5650, slot->texture.data, slot->texWidth, slot->texHeight}, x, y, width, height, 0, 0,
             0xffffffffu, 0, clipTop, kWidth, clipBottom);
}

void drawMetroHeader(const pspapp::App& app);
void drawTilesHeader(const pspapp::App& app);

void drawHeader(const pspapp::App& app) {
    static const int iconY[] = {38, 71, 104, 191, 221};
    const bool tile = app.preferences().tileHome();
    const bool mat = app.preferences().shellLayout();
    const bool navFocus = !tile && app.focusArea() == pspapp::FocusArea::Navigation;
    const int activeNav = app.utilityPage() ? 4 : navFocus ? app.navigationSelection() : app.tab() == pspapp::Tab::Mine ? 2 : 0;
    const bool compactHomeBar = isCompactPlanBHome(app);
    if (mat) {
        // Keep the full-height 42px Material Navigation Rail consistent across every shell screen,
        // and use a uniform 28px Top App Bar (inline Material tabs on Home).
        if (shellTheme == ShellTheme::Aero) {
            drawAeroGlassBar(0, 0, 42, 247, kMatRailBg | 0xff000000u, kPanelRaised | 0xff000000u);
            fillRect(42, 0, 1, 247, kMatOutline);
            drawAeroGlassBar(4, iconY[activeNav] - 3, 34, 25, kMatAppBar | 0xff000000u, kMatPrimaryContainer | 0xff000000u);
            drawOutlineClipped(4, iconY[activeNav] - 3, 34, 25, 1, navFocus ? kMatFocusRing : kMatOutline, 0, kHeight);
        } else if (shellTheme == ShellTheme::AppleHig) {
            fillRect(0, 0, 42, 247, kMatRailBg);
            fillRect(42, 0, 1, 247, kLine);
            fillRounded(6, iconY[activeNav] - 3, 30, 25, 6, navFocus ? kPink : kMatPrimaryContainer);
        } else {
            fillRect(0, 0, 42, 247, kMatRailBg);
            fillRect(42, 0, 1, 247, kLine);
            if (navFocus) drawDisc(21, iconY[activeNav] + 9, 15, kMatFocus);
        }
        for (int icon = 0; icon < 5; ++icon) {
            const uint32_t tint = (shellTheme == ShellTheme::AppleHig && navFocus && icon == activeNav)
                ? kMatOnPrimary
                : (icon == activeNav ? kPink : kTextDim);
            drawSidebarIcon(icon, 11, iconY[icon], 19, true, tint);
        }
        drawMaterialAppBar(43, kWidth - 43, 28, kMatAppBar);
    } else if (!tile) {
        for (int icon = 0; icon < 5; ++icon)
            drawSidebarIcon(icon, 6, iconY[icon], 19, app.preferences().darkTheme, kTextDim);
        fillRect(0, iconY[activeNav] - 1, navFocus ? 3 : 2, 22, kPink);
    }
    if (tile && !app.utilityPage()) {
        if (app.preferences().metro()) drawMetroHeader(app); else drawTilesHeader(app);
        return;
    }
    const int left = mat ? 54 : 38;
    const int span = mat ? 414 : 430;
    if (app.utilityPage()) {
        const char* title = pspapp::text(pspapp::TextId::page_settings_title, app.preferences().locale);
        switch (app.screen()) {
            case pspapp::Screen::Update:
                title = pspapp::text(pspapp::TextId::page_update_title, app.preferences().locale); break;
            case pspapp::Screen::About:
                title = pspapp::text(pspapp::TextId::page_about_title, app.preferences().locale); break;
            case pspapp::Screen::Licenses:
                title = pspapp::text(pspapp::TextId::page_licenses_title, app.preferences().locale); break;
            case pspapp::Screen::LicenseText:
                title = pspapp::text(pspapp::TextId::page_license_text_title, app.preferences().locale); break;
            default: break;
        }
        if (tile) { drawText(12, 4, 0.9f, kText, title, 440); return; }
        drawText(left, mat ? 5 : 3, 0.9f, mat ? kMatOnAppBar : kText, title, span - 40);
        if (!mat) fillRect(38, 26, 430, 1, kLine);
        return;
    }
    if (!compactHomeBar) {
        drawText(left, mat ? 5 : 3, 0.9f, mat ? kMatOnAppBar : kText,
                 app.tab() == pspapp::Tab::Mine ? "我的" : app.tab() == pspapp::Tab::Search ? "搜索" : "首页", 290);
    }
    if (!mat) fillRect(38, 26, 430, 1, kLine);
    if (app.tab() == pspapp::Tab::Search) {
        if (app.searchView() == pspapp::SearchView::Results) {
            const pspapp::SearchType types[3] = {
                pspapp::SearchType::Video, pspapp::SearchType::Bangumi, pspapp::SearchType::Cinema};
            const uint32_t activeCol = mat ? kMatOnAppBar : kPink;
            const uint32_t dimCol = mat ? kMatAppBarDim : kTextDim;
            const int iconY = mat ? 8 : 6;
            const int labelY = mat ? 6 : 5;
            const int lW = bitmapMeasure(BTN_L, 12);
            const int rW = bitmapMeasure(BTN_R, 12);
            int totalW = lW + 6 + rW;
            int tabWs[3]{};
            for (int i = 0; i < 3; ++i) {
                tabWs[i] = std::max(32, bitmapMeasure(pspapp::searchTypeLabel(types[i]), 12) + 8);
                totalW += tabWs[i] + (i < 2 ? 6 : 0);
            }
            int x = (mat ? (left + span) : 468) - totalW;
            drawText(x, iconY, 0.5f, dimCol, BTN_L, lW + 4);
            x += lW + 6;
            for (int i = 0; i < 3; ++i) {
                const bool sel = app.searchType() == types[i];
                drawText(x, labelY, 0.6f, sel ? activeCol : dimCol, pspapp::searchTypeLabel(types[i]), tabWs[i], true);
                if (sel) fillRect(x + 4, mat ? 25 : 24, tabWs[i] - 8, mat ? 3 : 2, activeCol);
                x += tabWs[i] + (i < 2 ? 6 : 0);
            }
            drawText(x + 2, iconY, 0.5f, dimCol, BTN_R, rW + 4);
            return;
        }
        const char* meta = app.searchView() == pspapp::SearchView::History ? "历史" : "热搜";
        if (mat) {
            drawText(426, 8, 0.5f, kMatAppBarDim, meta, 42);
        } else {
            drawText(430, 6, 0.5f, kTextDim, meta, 40);
        }
        return;
    }
    if (app.tab() != pspapp::Tab::Mine) {
        const char* labels[] = {"推荐", "热门", "搜索", "发现"};
        if (mat) {
            const bool catFocus = app.focusArea() == pspapp::FocusArea::Categories;
            const bool dark = app.preferences().darkTheme;
            // Tab indicator slides between tabs over 250 ms.
            static float indicatorFrom[2], indicatorTo[2] = {-1.f, 0.f};
            static uint64_t indicatorStartUs = 0;
            int tx = left;
            int tabXs[4]{}, tabWs[4]{};
            for (int i = 0; i < 4; ++i) {
                tabXs[i] = tx;
                tabWs[i] = std::max(44, bitmapMeasure(labels[i], 12) + 18);
                tx += tabWs[i] + (shellTheme == ShellTheme::AppleHig ? 4 : 8);
            }
            const int activeTab = std::max(0, std::min(3, static_cast<int>(app.tab())));
            if (indicatorTo[0] != tabXs[activeTab] || indicatorTo[1] != tabWs[activeTab]) {
                const float e = mdStandard(motionProgress(indicatorStartUs, 250));
                const bool first = indicatorTo[0] < 0.f;
                indicatorFrom[0] = first ? tabXs[activeTab] : indicatorFrom[0] + (tabXs[activeTab] - indicatorFrom[0]) * e;
                indicatorFrom[1] = first ? tabWs[activeTab] : indicatorFrom[1] + (tabWs[activeTab] - indicatorFrom[1]) * e;
                indicatorTo[0] = static_cast<float>(tabXs[activeTab]);
                indicatorTo[1] = static_cast<float>(tabWs[activeTab]);
                indicatorStartUs = first ? 0 : motionNowUs();
            }
            const float e = mdStandard(motionProgress(indicatorStartUs, 250));
            const int ix = static_cast<int>(indicatorFrom[0] + (indicatorTo[0] - indicatorFrom[0]) * e + 0.5f);
            const int iw = static_cast<int>(indicatorFrom[1] + (indicatorTo[1] - indicatorFrom[1]) * e + 0.5f);
            if (shellTheme == ShellTheme::AppleHig) {
                // iOS/macOS segmented control track + sliding elevated capsule thumb.
                const int trackW = (tabXs[3] + tabWs[3]) - left + 4;
                fillRounded(left - 2, 4, trackW, 20, 6, kPanelRaised);
                fillRounded(ix, 6, iw, 16, 5, catFocus ? kPink : kMatFocusTabFill);
                for (int i = 0; i < 4; ++i) {
                    const uint32_t ink = (i == activeTab && catFocus) ? kMatOnPrimary
                                       : (i == activeTab) ? kText : kTextDim;
                    drawText(tabXs[i], 7, 0.5f, ink, labels[i], tabWs[i], true);
                }
            } else if (shellTheme == ShellTheme::Aero) {
                fillRounded(ix, 5, iw, 19, 3, kMatFocusRing);
                drawAeroGlassBar(ix + 1, 6, std::max(0, iw - 2), 17, kPanel | 0xff000000u, kMatPrimaryContainer | 0xff000000u);
                for (int i = 0; i < 4; ++i) {
                    const bool active = i == activeTab;
                    drawText(tabXs[i], 8, 0.5f, active ? kMatOnPrimaryContainer : kMatAppBarDim, labels[i], tabWs[i], true);
                }
            } else {
                for (int i = 0; i < 4; ++i) {
                    const bool active = i == activeTab;
                    const uint32_t tabInk = active ? (dark ? kPink : kMatOnAppBar) : kMatAppBarDim;
                    if (active && catFocus)
                        geSprite(TexState{}, tabXs[i], 4, tabWs[i], 22, 0, 0, dark ? color(255, 255, 255, 31) : color(255, 255, 255, 61));
                    drawText(tabXs[i], 7, 0.5f, tabInk, labels[i], tabWs[i], true);
                }
                const uint32_t barColor = dark ? kPink : kMatOnAppBar;
                fillRect(ix, 25, iw, 3, barColor);
            }
        } else {
            for (int i = 0; i < 4; ++i) {
                drawText(39 + i * 56, 30, 0.5f, static_cast<int>(app.tab()) == i ? kPink : kTextDim,
                         labels[i], 48);
                if (app.focusArea() == pspapp::FocusArea::Categories && static_cast<int>(app.tab()) == i)
                    fillRect(39 + i * 56, 46, 24, 2, kPink);
            }
        }
    }
}

void drawFooter(const pspapp::App& app) {
    static std::string lastStatus;
    static uint64_t statusUntil = 0;
    const uint64_t nowTicks = sceKernelGetSystemTimeWide();
    const char* confirm = app.preferences().confirmButton();
    const char* back = app.preferences().backButton();
    if (lastStatus != app.status()) {
        lastStatus = app.status();
        statusUntil = nowTicks + 2000000;
    }
    const bool music = app.screen() == pspapp::Screen::Music;
    constexpr int kStatusBarY = 247;
    constexpr int kStatusBarH = kHeight - kStatusBarY;  // 25px (247..272)
    if (music) {
        const auto panel = app.musicPanel();
        const auto hint = uiText(app, panel == pspapp::MusicPanel::Queue ? pspapp::TextId::hint_music_queue
                                   : panel == pspapp::MusicPanel::Lyrics ? pspapp::TextId::hint_music_lyrics
                                                                          : pspapp::TextId::hint_music,
                                 {{"confirm", confirm}, {"back", back}});
        drawText(28, 254, 0.46f, color(255, 255, 255, 118), hint, 428);
        return;
    }
    if (app.screen() == pspapp::Screen::Detail && app.preferences().shellLayout()) {
        // Authentic Material 2 bottom bar matching PlaybackOsd — context-aware confirm hint, zero dots.
        fillRect(0, pspapp::detail_layout::kFooterY - 1, kWidth, 1, kLine);
        fillRect(0, pspapp::detail_layout::kFooterY, kWidth, kHeight - pspapp::detail_layout::kFooterY, kPanel);
        const int act = app.detailAction();
        const char* actLabel = act == 1 ? " 点赞/长按三连"
                             : act == 2 ? " 投币"
                             : act == 3 ? " 收藏"
                             : act == 4 ? " 音乐"
                             : " 全屏";
        const std::string detailHint = !app.detailReady()
            ? ("正在加载…  " + std::string(back) + " 返回")
            : (BTN_LEFT_RIGHT " 选操作  " + std::string(confirm) + actLabel + "  " BTN_L BTN_R " 切页  " BTN_SQUARE " 稍后  " + std::string(back) + " 返回");
        drawText(pspapp::detail_layout::kMarginX, pspapp::detail_layout::kFooterY + 1, 0.46f, kTextDim, detailHint, 464);
        return;
    }
    if (app.preferences().shellLayout()) {
        if (shellTheme == ShellTheme::Aero) {
            drawAeroGlassBar(0, kStatusBarY, kWidth, kStatusBarH,
                             kMatAppBar | 0xff000000u, kMatAppBarBottom | 0xff000000u);
            fillRect(0, kStatusBarY, kWidth, 1, kMatOutline);
            geSprite(TexState{}, 0, kStatusBarY + 1, kWidth, 1, 0, 0, kMatGlassHighlight);
        } else if (shellTheme == ShellTheme::AppleHig) {
            fillRect(0, kStatusBarY, kWidth, kStatusBarH, kMatAppBar);
            fillRect(0, kStatusBarY, kWidth, 1, kLine);
        } else {
            fillRect(0, kStatusBarY, kWidth, kStatusBarH, kPanel);
            fillRect(0, kStatusBarY, kWidth, 1, kLine);
        }
    } else {
        fillRect(0, kStatusBarY, kWidth, kStatusBarH, app.preferences().metro() ? kBackground : kPanel);
        fillRect(0, kStatusBarY, kWidth, 1, kLine);
    }
    std::string hint;
    if (app.utilityPage()) {
        if (app.screen() == pspapp::Screen::Settings)
            hint = uiText(app, pspapp::TextId::hint_settings, {{"confirm", confirm}, {"back", back}});
        else if (app.screen() == pspapp::Screen::Licenses)
            hint = uiText(app, pspapp::TextId::hint_licenses, {{"confirm", confirm}, {"back", back}});
        else if (app.screen() == pspapp::Screen::LicenseText)
            hint = uiText(app, pspapp::TextId::hint_license_text, {{"back", back}});
        else if (app.screen() == pspapp::Screen::Update)
            hint = uiText(app, app.updateBusy() ? pspapp::TextId::hint_update_busy : pspapp::TextId::hint_update,
                          {{"confirm", confirm}, {"back", back}});
        else if (app.screen() == pspapp::Screen::About)
            hint = uiText(app, pspapp::TextId::hint_about, {{"confirm", confirm}, {"back", back}});
        else hint = uiText(app, pspapp::TextId::hint_back_settings, {{"back", back}});
    } else if (app.screen() == pspapp::Screen::Login) {
        hint = uiText(app, pspapp::TextId::hint_login, {{"back", back}});
    } else if (app.busy()) {
        const char *progress = network_progress_message();
        hint = uiText(app, pspapp::TextId::hint_busy,
                      {{"progress", progress[0] ? progress : app.status()}, {"back", back}});
    } else if (app.tileHubVisible()) {
        hint = uiText(app, pspapp::TextId::hint_tiles, {{"confirm", confirm}});
    } else if (app.commentPage()) {
        const bool thread = app.screen() == pspapp::Screen::Browse &&
                            app.browsePage().request.kind == pspapp::BrowseKind::Replies;
        const auto id = app.commentMenuOpen() ? pspapp::TextId::hint_comment_menu
                      : app.commentExpanded()
                          ? (app.commentCanOpenReplies() ? pspapp::TextId::hint_comment_expanded_replies
                                                         : pspapp::TextId::hint_comment_expanded)
                      : thread ? pspapp::TextId::hint_reply_list : pspapp::TextId::hint_comment_list;
        hint = uiText(app, id, {{"confirm", confirm}, {"back", back}});
    } else if (app.focusArea() == pspapp::FocusArea::Navigation) {
        hint = uiText(app, pspapp::TextId::hint_navigation, {{"confirm", confirm}});
    } else if (app.focusArea() == pspapp::FocusArea::Categories) {
        hint = uiText(app, pspapp::TextId::hint_categories);
    } else if (app.screen() == pspapp::Screen::Detail && !app.detailReady()) {
        hint = uiText(app, pspapp::TextId::hint_detail_loading, {{"back", back}});
    } else if (app.screen() == pspapp::Screen::Detail) {
        const auto id = app.detail().collection.episodes.empty()
            ? pspapp::TextId::hint_detail : pspapp::TextId::hint_detail_collection;
        hint = uiText(app, id,
                      {{"confirm", confirm}, {"action", app.detailStartMs() > 0
                          ? pspapp::text(pspapp::TextId::value_resume, app.preferences().locale)
                          : pspapp::text(pspapp::TextId::value_play, app.preferences().locale)},
                       {"back", back}});
    } else if (app.screen() == pspapp::Screen::Browse) {
        const auto& page = app.browsePage();
        if (app.atTabRoot()) {
            hint = uiText(app, pspapp::TextId::hint_browse_root,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Text) {
            hint = uiText(app, pspapp::TextId::hint_browse_text, {{"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Image) {
            hint = uiText(app, pspapp::TextId::hint_browse_image, {{"back", back}});
#if BILI_EXTENDED_FEATURES
        } else if (app.pgcFilterOpen()) {
            hint = uiText(app, pspapp::TextId::hint_browse_pgc_filter,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::PgcIndex) {
            hint = uiText(app, pspapp::TextId::hint_browse_pgc_index,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Bangumi ||
                   page.request.kind == pspapp::BrowseKind::Cinema) {
            hint = uiText(app, pspapp::TextId::hint_browse_pgc_tabs,
                          {{"confirm", confirm}, {"back", back}});
#endif
        } else if (pspapp::isPgcPosterPage(page.request.kind)) {
            hint = uiText(app, pspapp::TextId::hint_browse_pgc,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Season) {
            hint = uiText(app, pspapp::TextId::hint_browse_season,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::VideoCollection) {
            hint = uiText(app, pspapp::TextId::hint_browse_collection,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Space) {
            hint = uiText(app, page.followed ? pspapp::TextId::hint_browse_space_follow
                                             : pspapp::TextId::hint_browse_space_unfollow,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::DynamicFeed) {
            hint = uiText(app, pspapp::TextId::hint_browse_dynamic_feed,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::DynamicDetail) {
            hint = uiText(app, page.followed ? pspapp::TextId::hint_browse_dynamic_unlike
                                             : pspapp::TextId::hint_browse_dynamic_like,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::ChooseCollection) {
            const bool removesCollection = !page.items.empty() &&
                app.browseSelection() < page.items.size() && page.items[app.browseSelection()].duration;
            hint = uiText(app, removesCollection ? pspapp::TextId::hint_browse_collection_remove
                                                 : pspapp::TextId::hint_browse_collection_add,
                          {{"confirm", confirm}, {"back", back}});
        } else if (page.request.kind == pspapp::BrowseKind::Conversation ||
                   page.request.kind == pspapp::BrowseKind::Comments ||
                   page.request.kind == pspapp::BrowseKind::Replies) {
            hint = uiText(app, pspapp::TextId::hint_browse_conversation,
                          {{"confirm", confirm}, {"back", back}});
        } else {
            hint = uiText(app, pspapp::TextId::hint_browse_default,
                          {{"confirm", confirm}, {"back", back}});
        }
    } else if (app.screen() == pspapp::Screen::Comments) {
        hint = uiText(app, pspapp::TextId::hint_comments, {{"confirm", confirm}});
    } else if (app.tab() == pspapp::Tab::Search) {
        if (app.searchView() == pspapp::SearchView::History) {
            hint = uiText(app, pspapp::TextId::hint_search_history,
                          {{"confirm", confirm}, {"back", back}});
        } else if (app.searchView() == pspapp::SearchView::Landing) {
            hint = uiText(app, pspapp::TextId::hint_search_landing,
                          {{"confirm", confirm}, {"back", back}});
        } else {
            hint = uiText(app, pspapp::TextId::hint_search_results,
                          {{"confirm", confirm}, {"back", back}});
        }
    } else if (app.tab() == pspapp::Tab::Mine) {
        hint = uiText(app, pspapp::TextId::hint_mine, {{"confirm", confirm}, {"back", back}});
    } else {
        hint = uiText(app, pspapp::TextId::hint_home, {{"confirm", confirm}});
    }
    if (app.screen() != pspapp::Screen::Login && !app.busy() &&
        (nowTicks < statusUntil ||
         app.playbackFailed()) &&
        !lastStatus.empty())
        hint = lastStatus;
    if (app.busy() && !app.pollingLogin()) {
        // Keep the 3px progress bar strictly inside the top strip of the status bar (y=248..251)
        // so it never overlaps the hint text drawn at y=255..267.
        constexpr int trackY = kStatusBarY + 1;
        fillRect(0, trackY, kWidth, 3, app.preferences().shellLayout() ? kMatPrimaryContainer : kPanelRaised);
        const unsigned total = transfer_total_kb;
        const unsigned now = transfer_kb;
        if (total) {
            int width = static_cast<int>(static_cast<uint64_t>(now) * kWidth / total);
            width = std::max(4, std::min(kWidth, width));
            fillRect(0, trackY, width, 3, kPink);
        } else {
            constexpr int span = 112;
            const int head = static_cast<int>((sceKernelGetSystemTimeLow() / 6500) % (kWidth + span)) - span;
            const int x0 = std::max(0, head), x1 = std::min(kWidth, head + span);
            if (x1 > x0) fillRect(x0, trackY, x1 - x0, 3, kPink);
        }
    }
    const uint32_t hintInk = (shellTheme == ShellTheme::Aero) ? kMatOnAppBar : kTextDim;
    if (isCompactPlanBHome(app) && !app.busy() && app.focusArea() == pspapp::FocusArea::Content &&
        !app.cards().empty() && nowTicks >= statusUntil && !app.playbackFailed()) {
        const auto& focused = app.cards()[std::min(app.selection(), app.cards().size() - 1)];
        const std::string keys = std::string(confirm) + " 播放   " BTN_SQUARE " 搜索   " BTN_TRIANGLE " 刷新";
        const int kw = bitmapMeasure(keys, 12);
        const int titleRight = std::max(60, kWidth - kw - 18);
        drawText(12, 255, 0.46f, (shellTheme == ShellTheme::Aero) ? kMatOnAppBar : kText,
                 focused.title, titleRight - 12);
        drawText(kWidth - kw - 10, 255, 0.46f, hintInk, keys, kw + 4);
        return;
    }
    drawText(12, 255, 0.46f, hintInk, hint, 456);
}

// ---- Tile home screen -------------------------------------------------------------------
// A Metro-style panorama. Layout and d-pad navigation come from tile_layout.hpp. Everything
// is drawn on the CPU into the framebuffer, so effects are cheap 2D tricks: a tile "flips"
// by squeezing its height about its centre line, and fades by blending with the background.
// Animation is time based (not frame based) so it looks the same if a frame is dropped.


// Fills a rectangle with `shade` at the given opacity (0..255), clipped to the screen.
void blendRect(int x, int y, int width, int height, uint32_t shade, unsigned alpha) {
    if (alpha >= 250) { fillRect(x, y, width, height, shade); return; }
    if (!alpha || width <= 0 || height <= 0) return;
    geSprite(TexState{}, x, y, width, height, 0, 0, (shade & 0x00ffffffu) | (alpha << 24));
}

// Large page titles and the big numbers on live tiles, drawn from the 32 px title font. If the
// font file is missing, or a character is not in it, the text falls back to normal 16 px type.
void drawTitleText(int x, int y, uint32_t shade, std::string_view text, int maxWidth) {
    const int width = titleFontReady() ? titleMeasure(text) : -1;
    if (width < 0) { drawText(x, y + 10, 0.9f, shade, text, maxWidth); return; }
    const int right = std::min(kWidth, x + maxWidth);
    const uint32_t solid = (shade & 0xff000000u) ? shade : (shade | 0xff000000u);
    for (size_t pos = 0; pos < text.size();) {
        const auto* cell = titleCell(bitmapNext(text, pos));
        if (!cell) continue;
        if (x + cell->advance > right) break;
        drawGlyphCell(titleAtlas.tex(), *cell, x, y, 1, solid, 0, 0, right, kHeight);
        x += cell->advance;
    }
}

// Tiles style: 16 px text drawn at double size (32 px) for the big numbers on live tiles.
void drawBigText(int x, int y, uint32_t shade, std::string_view text, int maxWidth) {
    const int right = std::min(kWidth, x + maxWidth);
    const uint32_t solid = (shade & 0xff000000u) ? shade : (shade | 0xff000000u);
    for (size_t pos = 0; pos < text.size();) {
        const auto* cell = bodyCell(bitmapNext(text, pos), 16);
        if (!cell) continue;
        if (x + cell->advance * 2 > right) break;
        drawGlyphCell(bodyAtlas.tex(), *cell, x, y, 2, solid, 0, 0, kWidth, kHeight);
        x += cell->advance * 2;
    }
}

void drawIconGlyph(int icon, int x, int y, int size) {
    drawSidebarIcon(icon, x, y, size, true, color(255, 255, 255));
}

// ---- Line icons: small vector shapes (32x32 grid) rendered with antialiasing and cached.
enum IconId { IconHome, IconFire, IconUser, IconSearch, IconClock, IconMail, IconGear, IconCompass, IconReply,
              IconHeart, IconList, IconMore, IconPrev, IconNext, IconRepeat, IconRepeatOne, IconOnce,
              IconLyrics, IconNote, IconCount };
struct IconSeg { float x1, y1, x2, y2; };
struct IconCircle { float cx, cy, r; };
struct IconShape { std::vector<IconSeg> segs; std::vector<IconCircle> circles; };

void iconPoly(IconShape& shape, std::initializer_list<float> points, bool closed = false) {
    const float* p = points.begin();
    const size_t count = points.size() / 2;
    for (size_t i = 0; i + 1 < count; ++i) shape.segs.push_back({p[i * 2], p[i * 2 + 1], p[i * 2 + 2], p[i * 2 + 3]});
    if (closed && count > 2) shape.segs.push_back({p[count * 2 - 2], p[count * 2 - 1], p[0], p[1]});
}

IconShape buildIcon(int id) {
    IconShape s;
    switch (id) {
        case IconHome:
            iconPoly(s, {4, 15, 16, 4, 28, 15});
            iconPoly(s, {7, 13, 7, 28, 13, 28, 13, 19, 19, 19, 19, 28, 25, 28, 25, 13});
            break;
        case IconFire:
            iconPoly(s, {16, 3, 18, 8, 22, 11, 24, 16, 24, 19, 23, 23, 20, 26.5f, 16, 27.5f, 12, 26.5f, 9, 23, 8, 19,
                         9, 15, 11, 11, 13, 14, 15, 14, 16, 10, 16, 3});
            break;
        case IconUser:
            s.circles.push_back({16, 11, 6});
            iconPoly(s, {4, 29, 5, 24.5f, 8.5f, 21, 12, 19.5f, 16, 19, 20, 19.5f, 23.5f, 21, 27, 24.5f, 28, 29});
            break;
        case IconSearch:
            s.circles.push_back({13, 13, 8});
            iconPoly(s, {19, 19, 28, 28});
            break;
        case IconClock:
            s.circles.push_back({16, 16, 12});
            iconPoly(s, {16, 8, 16, 16, 22, 20});
            break;
        case IconMail:
            iconPoly(s, {3, 7, 29, 7, 29, 25, 3, 25}, true);
            iconPoly(s, {3, 8, 16, 18, 29, 8});
            break;
        case IconGear:
            s.circles.push_back({16, 16, 5});
            iconPoly(s, {16, 2, 16, 7}); iconPoly(s, {16, 25, 16, 30}); iconPoly(s, {2, 16, 7, 16});
            iconPoly(s, {25, 16, 30, 16}); iconPoly(s, {6, 6, 9.5f, 9.5f}); iconPoly(s, {22.5f, 22.5f, 26, 26});
            iconPoly(s, {26, 6, 22.5f, 9.5f}); iconPoly(s, {9.5f, 22.5f, 6, 26});
            break;
        case IconCompass:
            s.circles.push_back({16, 16, 12});
            iconPoly(s, {21, 11, 18, 18, 11, 21, 14, 14}, true);
            break;
        case IconReply:
            iconPoly(s, {4, 6, 28, 6, 28, 21, 15, 21, 9, 27, 9, 21, 4, 21}, true);
            break;
        case IconHeart:
            iconPoly(s, {16, 27, 6, 17, 4, 12, 6, 7, 11, 5.5f, 15, 8, 16, 10, 17, 8, 21, 5.5f, 26, 7, 28, 12, 26, 17, 16, 27});
            break;
        case IconList:
            iconPoly(s, {5, 9, 27, 9}); iconPoly(s, {5, 16, 27, 16}); iconPoly(s, {5, 23, 20, 23});
            break;
        case IconMore:
            s.circles.push_back({8, 16, 1.6f}); s.circles.push_back({16, 16, 1.6f}); s.circles.push_back({24, 16, 1.6f});
            break;
        case IconPrev:
            iconPoly(s, {7, 7, 7, 25});
            iconPoly(s, {25, 7, 25, 25, 11, 16}, true);
            break;
        case IconNext:
            iconPoly(s, {25, 7, 25, 25});
            iconPoly(s, {7, 7, 7, 25, 21, 16}, true);
            break;
        case IconRepeat:
        case IconRepeatOne:
            iconPoly(s, {6, 13, 6, 11, 8, 9, 24, 9});
            iconPoly(s, {21, 6, 24, 9, 21, 12});
            iconPoly(s, {26, 19, 26, 21, 24, 23, 8, 23});
            iconPoly(s, {11, 20, 8, 23, 11, 26});
            if (id == IconRepeatOne) iconPoly(s, {14, 14, 16.5f, 12, 16.5f, 20});
            break;
        case IconOnce:
            iconPoly(s, {4, 16, 21, 16});
            iconPoly(s, {16, 11, 21, 16, 16, 21});
            iconPoly(s, {27, 9, 27, 23});
            break;
        case IconLyrics:
            iconPoly(s, {4, 6, 28, 6, 28, 22, 14, 22, 9, 27, 9, 22, 4, 22}, true);
            iconPoly(s, {9, 12, 23, 12}); iconPoly(s, {9, 17, 18, 17});
            break;
        case IconNote:
            iconPoly(s, {12, 24, 12, 8, 24, 6, 24, 22});
            s.circles.push_back({9, 24, 3}); s.circles.push_back({21, 22, 3});
            break;
    }
    return s;
}

float segmentDistance(const IconSeg& g, float px, float py) {
    const float dx = g.x2 - g.x1, dy = g.y2 - g.y1;
    const float length2 = dx * dx + dy * dy;
    float t = length2 > 0.f ? ((px - g.x1) * dx + (py - g.y1) * dy) / length2 : 0.f;
    t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    const float cx = g.x1 + dx * t - px, cy = g.y1 + dy * t - py;
    return std::sqrt(cx * cx + cy * cy);
}

// Returns an alpha bitmap (size x size) for the icon; built on first use.
const std::vector<uint8_t>& iconBitmap(int id, int size) {
    // One cached bitmap per icon and size; only the sizes the UI uses are supported.
    static const int kSizes[] = {22, 26, 40};
    static std::vector<uint8_t> cache[IconCount][3];
    static const std::vector<uint8_t> none;
    int slot = -1;
    for (int k = 0; k < 3; ++k) if (kSizes[k] == size) slot = k;
    if (slot < 0) return none;
    std::vector<uint8_t>& bitmap = cache[id][slot];
    if (!bitmap.empty()) return bitmap;
    const IconShape shape = buildIcon(id);
    const float scale = 32.f / size, halfStroke = size > 30 ? 1.25f : 1.0f;
    bitmap.assign(static_cast<size_t>(size) * size, 0);
    for (int py = 0; py < size; ++py) for (int px = 0; px < size; ++px) {
        const float gx = (px + 0.5f) * scale, gy = (py + 0.5f) * scale;
        float nearest = 1e9f;
        for (const auto& seg : shape.segs) nearest = std::min(nearest, segmentDistance(seg, gx, gy));
        for (const auto& circle : shape.circles)
            nearest = std::min(nearest, std::fabs(std::sqrt((gx - circle.cx) * (gx - circle.cx) +
                                                           (gy - circle.cy) * (gy - circle.cy)) - circle.r));
        const float coverage = halfStroke + 0.5f - nearest / scale;
        bitmap[static_cast<size_t>(py) * size + px] = static_cast<uint8_t>(255.f * (coverage < 0.f ? 0.f : coverage > 1.f ? 1.f : coverage));
    }
    return bitmap;
}

void drawLineIcon(int id, int x, int y, int size, uint32_t shade) {
    if (id < 0 || id >= IconCount) return;
    const uint32_t key = (2u << 28) | (static_cast<uint32_t>(id) << 8) | static_cast<uint32_t>(size);
    const SpriteRef* ref = maskSprite(key);
    if (!ref) {
        const auto& bitmap = iconBitmap(id, size);
        if (bitmap.empty()) return;
        ref = addMaskSprite(key, size, size, bitmap.data());
    }
    if (ref) drawMask(*ref, x, y, shade);
}

// Top status strip: clock and battery on the right.
void drawStatusBar() {
    ScePspDateTime now{};
    sceRtcGetCurrentClockLocalTime(&now);
    char clock[16];
    std::snprintf(clock, sizeof(clock), "%d:%02d", now.hour, now.minute);
    int percent = scePowerGetBatteryLifePercent();
    if (percent < 0 || percent > 100) percent = 100;
    drawText(446 - bitmapMeasure(clock, 12), 1, 0.42f, kTextDim, clock, 60);
    fillRect(452, 3, 16, 7, kTextDim);
    fillRect(453, 4, 14, 5, kBackground);
    fillRect(454, 5, std::max(1, percent * 12 / 100), 3, kTextDim);
    fillRect(468, 5, 2, 3, kTextDim);
}

float clamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }
float easeOut(float t) { t = 1.f - clamp01(t); return 1.f - t * t * t; }
float easeIn(float t) { t = clamp01(t); return t * t; }

struct HubFx {
    bool wasVisible = false;
    int64_t enterMs = 0;        // when the tile screen last appeared
    bool ringReady = false;
    float ring[4]{};            // focus ring rectangle in panorama coordinates
    float pan = 0.f, panTarget = 0.f;
};
HubFx hubFx;

// Per-tile entrance (staggered left to right) and launch (the chosen tile leaves last).
struct TileMotion { float scale = 1.f; float opacity = 1.f; bool back = false; };

TileMotion tileMotion(const pspapp::App& app, int index, bool live, int64_t now) {
    using namespace pspapp;
    TileMotion motion;
    const TileSpec& tile = kTiles[index];
    const int launch = app.tileLaunchMs();
    if (launch >= 0) {
        const int distance = std::abs(tile.col - kTiles[app.tileSelection()].col);
        const bool chosen = index == app.tileSelection();
        const float delay = chosen ? 60.f : distance * 10.f;
        const float out = clamp01((launch - delay) / 150.f);
        motion.scale = 1.f - easeIn(out);
        motion.opacity = 1.f - out * 0.4f;
        if (chosen && launch < 60) motion.scale = 1.f - 0.07f * easeOut(launch / 60.f);  // press
        return motion;
    }
    const float in = clamp01((now - hubFx.enterMs - (tile.col * 30 + tile.row * 15)) / 260.f);
    if (in < 1.f) {
        motion.scale = std::max(0.02f, easeOut(in));
        motion.opacity = easeOut(in);
        return motion;
    }
    if (live) {
        // Live tile: flip to the back face for a few seconds, then back again.
        const int64_t period = 6200 + (index % 3) * 700;
        const int64_t t = now - hubFx.enterMs - 2400 - index * 900;
        if (t >= 0) {
            const int m = static_cast<int>(t % period);
            if (m < 330) { motion.scale = 1.f - easeIn(m / 330.f); }
            else if (m < 660) { motion.back = true; motion.scale = easeOut((m - 330) / 330.f); }
            else if (m < 3300) { motion.back = true; }
            else if (m < 3630) { motion.back = true; motion.scale = 1.f - easeIn((m - 3300) / 330.f); }
            else if (m < 3960) { motion.scale = easeOut((m - 3630) / 330.f); }
            motion.scale = std::max(motion.scale, 0.02f);
        }
    }
    return motion;
}

std::string lowered(std::string label) {
    for (char& c : label) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return label;
}

void drawHub(const pspapp::App& app, int64_t now) {
    using namespace pspapp;
    struct Look { TileId id; TextId label; int icon; uint32_t shade; };
    static const Look looks[] = {
        {TileId::Recommend, TextId::tile_recommend, IconHome, color(0, 80, 239)},
        {TileId::Hots,      TextId::tile_hots,      IconFire, color(216, 0, 115)},
        {TileId::Search,    TextId::tile_search,    IconSearch, color(100, 118, 135)},
        {TileId::Discover,  TextId::tile_discover,  IconCompass, color(162, 0, 37)},
        {TileId::Dynamic,   TextId::tile_dynamic,   IconUser, color(0, 171, 169)},
        {TileId::Inbox,     TextId::tile_inbox,     IconMail, color(0, 80, 239)},
        {TileId::Mine,      TextId::tile_mine,      IconClock, color(250, 104, 0)},
        {TileId::Settings,  TextId::tile_settings,  IconGear, color(100, 118, 135)},
    };
    const Locale locale = app.preferences().locale;
    const uint32_t white = color(255, 255, 255), softWhite = color(228, 232, 240);

    drawStatusBar();

    // Smooth scrolling toward the pan that keeps the selection on screen.
    hubFx.panTarget = static_cast<float>(tilePan(app.tileSelection(), static_cast<int>(hubFx.panTarget)));
    hubFx.pan += (hubFx.panTarget - hubFx.pan) * 0.22f;
    if (std::fabs(hubFx.panTarget - hubFx.pan) < 0.4f) hubFx.pan = hubFx.panTarget;
    else markAnimating();
    if (now - hubFx.enterMs < 720 || app.tileLaunchMs() >= 0) markAnimating();
    const float pan = hubFx.pan;

    // Large light title: slides in on entrance and drifts slower than the tiles (parallax).
    const float titleIn = easeOut((now - hubFx.enterMs) / 450.f);
    drawTitleText(kTileOriginX - static_cast<int>(pan * 0.35f) - static_cast<int>((1.f - titleIn) * 36.f), 5,
                   shadeMix(kBackground, kText, static_cast<unsigned>(titleIn * 256.f)),
                   lowered(text(TextId::tile_title, locale)), 300);

    for (int i = 0; i < kTileCount; ++i) {
        const TileSpec& tile = kTiles[i];
        const Look* look = nullptr;
        for (const Look& candidate : looks) if (candidate.id == tile.id) look = &candidate;
        if (!look) continue;
        const int x = tileX(tile) - static_cast<int>(pan + 0.5f), y = tileY(tile), w = tileWidth(tile), h = tileHeight(tile);
        if (x + w + 4 < 0 || x - 4 >= kWidth) continue;

        std::string big, small;
        const bool live = app.tileLive(tile.id, big, small);
        const TileMotion motion = tileMotion(app, i, live, now);

        // Squeeze about the centre line (flip) and slightly in width (depth).
        const int drawH = std::max(1, static_cast<int>(h * motion.scale));
        const int drawW = static_cast<int>(w * (0.88f + 0.12f * motion.scale));
        const int drawX = x + (w - drawW) / 2, drawY = y + (h - drawH) / 2;
        const uint32_t face = motion.back ? shadeMix(look->shade, color(0, 0, 0), 56) : look->shade;
        blendRect(drawX, drawY, drawW, drawH, face, static_cast<unsigned>(motion.opacity * 255.f));
        if (motion.scale < 0.96f || motion.opacity < 0.96f) continue;  // content only on a flat face

        const char* label = text(look->label, locale);
        if (motion.back) {
            drawTitleText(x + 8, y + 2, white, big, w - 16);
            if (tile.cols == 1) continue;
            drawWrapped(x + 8, y + h - 32, 0.5f, softWhite, small, w - 16, 2, 16);
        } else if (tile.cols == 1) {
            drawLineIcon(look->icon, x + (w - 26) / 2, y + (h - 26) / 2, 26, white);
        } else {
            drawLineIcon(look->icon, x + 8, y + 8, 40, white);
            const std::string subtitle = app.tileSubtitle(tile.id);
            if (!subtitle.empty()) drawText(x + 8, y + h - 34, 0.5f, softWhite, subtitle, w - 16);
            drawText(x + 8, y + h - 18, 0.5f, white, label, w - 16);
        }
    }

    // Focus ring glides between tiles instead of jumping.
    const TileSpec& selected = kTiles[app.tileSelection()];
    const float target[4] = {static_cast<float>(tileX(selected)), static_cast<float>(tileY(selected)),
                             static_cast<float>(tileWidth(selected)), static_cast<float>(tileHeight(selected))};
    if (!hubFx.ringReady) { for (int k = 0; k < 4; ++k) hubFx.ring[k] = target[k]; hubFx.ringReady = true; }
    for (int k = 0; k < 4; ++k) {
        hubFx.ring[k] += (target[k] - hubFx.ring[k]) * 0.38f;
        if (std::fabs(target[k] - hubFx.ring[k]) < 0.5f) hubFx.ring[k] = target[k];
        else markAnimating();
    }
    const int launch = app.tileLaunchMs();
    const bool entered = now - hubFx.enterMs > 700;
    if (entered && (launch < 0 || launch < 90)) {
        const int rx = static_cast<int>(hubFx.ring[0] - pan + 0.5f), ry = static_cast<int>(hubFx.ring[1] + 0.5f);
        const int rw = static_cast<int>(hubFx.ring[2] + 0.5f), rh = static_cast<int>(hubFx.ring[3] + 0.5f);
        fillRect(rx - 3, ry - 3, rw + 6, 2, kText);
        fillRect(rx - 3, ry + rh + 1, rw + 6, 2, kText);
        fillRect(rx - 3, ry - 3, 2, rh + 6, kText);
        fillRect(rx + rw + 1, ry - 3, 2, rh + 6, kText);
    }
}

void drawHubTiles(const pspapp::App& app, int64_t now) {
    using namespace pspapp;
    struct Look { TileId id; TextId label; int icon; uint32_t shade; };
    static const Look looks[] = {
        {TileId::Recommend, TextId::tile_recommend, 0, color(0, 80, 239)},
        {TileId::Hots,      TextId::tile_hots,     -1, color(216, 0, 115)},
        {TileId::Search,    TextId::tile_search,   -1, color(162, 0, 37)},
        {TileId::Discover,  TextId::tile_discover, -1, color(0, 171, 169)},
        {TileId::Dynamic,   TextId::tile_dynamic,   1, color(96, 169, 23)},
        {TileId::Inbox,     TextId::tile_inbox,     3, color(250, 104, 0)},
        {TileId::Mine,      TextId::tile_mine,      2, color(106, 0, 255)},
        {TileId::Settings,  TextId::tile_settings,  4, color(100, 118, 135)},
    };
    const Locale locale = app.preferences().locale;
    const uint32_t white = color(255, 255, 255), softWhite = color(228, 232, 240);

    // Smooth scrolling toward the pan that keeps the selection on screen.
    hubFx.panTarget = static_cast<float>(tilePan(app.tileSelection(), static_cast<int>(hubFx.panTarget)));
    hubFx.pan += (hubFx.panTarget - hubFx.pan) * 0.22f;
    if (std::fabs(hubFx.panTarget - hubFx.pan) < 0.4f) hubFx.pan = hubFx.panTarget;
    else markAnimating();
    if (now - hubFx.enterMs < 720 || app.tileLaunchMs() >= 0) markAnimating();
    const float pan = hubFx.pan;

    // Title slides in on entrance and drifts slower than the tiles (parallax).
    const float titleIn = easeOut((now - hubFx.enterMs) / 450.f);
    drawText(kTileOriginX - static_cast<int>(pan * 0.35f) - static_cast<int>((1.f - titleIn) * 36.f), 6, 0.9f,
             shadeMix(kBackground, kText, static_cast<unsigned>(titleIn * 256.f)),
             text(TextId::tile_title, locale), 300);

    for (int i = 0; i < kTileCount; ++i) {
        const TileSpec& tile = kTiles[i];
        const Look* look = nullptr;
        for (const Look& candidate : looks) if (candidate.id == tile.id) look = &candidate;
        if (!look) continue;
        const int x = tileX(tile) - static_cast<int>(pan + 0.5f), y = tileY(tile), w = tileWidth(tile), h = tileHeight(tile);
        if (x + w + 4 < 0 || x - 4 >= kWidth) continue;

        std::string big, small;
        const bool live = app.tileLive(tile.id, big, small);
        const TileMotion motion = tileMotion(app, i, live, now);

        // Squeeze about the centre line (flip) and slightly in width (depth).
        const int drawH = std::max(1, static_cast<int>(h * motion.scale));
        const int drawW = static_cast<int>(w * (0.88f + 0.12f * motion.scale));
        const int drawX = x + (w - drawW) / 2, drawY = y + (h - drawH) / 2;
        const uint32_t face = motion.back ? shadeMix(look->shade, color(0, 0, 0), 56) : look->shade;
        blendRect(drawX, drawY, drawW, drawH, face, static_cast<unsigned>(motion.opacity * 255.f));
        if (motion.scale < 0.96f || motion.opacity < 0.96f) continue;  // content only on a flat face

        const char* label = text(look->label, locale);
        if (motion.back) {
            drawBigText(x + 8, y + 6, white, big, w - 16);
            if (tile.cols == 1) continue;
            drawWrapped(x + 8, y + h - 32, 0.5f, softWhite, small, w - 16, 2, 16);
        } else if (tile.cols == 1) {
            if (look->icon >= 0) {
                drawIconGlyph(look->icon, x + (w - 22) / 2, y + 10, 22);
                drawText(x + 2, y + h - 18, 0.5f, white, label, w - 4, true);
            } else {
                const bool fits = bitmapMeasure(label, 16) <= w - 4;
                drawText(x + 2, y + (h - (fits ? 16 : 12)) / 2, fits ? 0.9f : 0.5f, white, label, w - 4, true);
            }
        } else {
            if (look->icon >= 0) drawIconGlyph(look->icon, x + 8, y + 8, 44);
            drawText(x + 8, y + h - 24, 0.9f, white, label, w - 16);
            const std::string subtitle = app.tileSubtitle(tile.id);
            if (!subtitle.empty()) drawText(x + 8, y + h - 42, 0.5f, softWhite, subtitle, w - 16);
        }
    }

    // Focus ring glides between tiles instead of jumping.
    const TileSpec& selected = kTiles[app.tileSelection()];
    const float target[4] = {static_cast<float>(tileX(selected)), static_cast<float>(tileY(selected)),
                             static_cast<float>(tileWidth(selected)), static_cast<float>(tileHeight(selected))};
    if (!hubFx.ringReady) { for (int k = 0; k < 4; ++k) hubFx.ring[k] = target[k]; hubFx.ringReady = true; }
    for (int k = 0; k < 4; ++k) {
        hubFx.ring[k] += (target[k] - hubFx.ring[k]) * 0.38f;
        if (std::fabs(target[k] - hubFx.ring[k]) < 0.5f) hubFx.ring[k] = target[k];
        else markAnimating();
    }
    const int launch = app.tileLaunchMs();
    const bool entered = now - hubFx.enterMs > 700;
    if (entered && (launch < 0 || launch < 90)) {
        const int rx = static_cast<int>(hubFx.ring[0] - pan + 0.5f), ry = static_cast<int>(hubFx.ring[1] + 0.5f);
        const int rw = static_cast<int>(hubFx.ring[2] + 0.5f), rh = static_cast<int>(hubFx.ring[3] + 0.5f);
        fillRect(rx - 3, ry - 3, rw + 6, 2, kText);
        fillRect(rx - 3, ry + rh + 1, rw + 6, 2, kText);
        fillRect(rx - 3, ry - 3, 2, rh + 6, kText);
        fillRect(rx + rw + 1, ry - 3, 2, rh + 6, kText);
    }
}

// ---- Tile pages ---------------------------------------------------------------------------
// With the tile theme on, every page shares the Metro look: flat palette, status bar, a large
// lowercase title with a pivot row, list rows with a small cover, a tinted selection that glides
// between rows, and a flip-in transition whenever the page changes. Navigation and data stay in
// App; this is drawing only.
constexpr int kListBottom = 252, kRowPitch = 36, kRowHeight = 34;
// Top of the Metro list area; pages without a pivot row (such as an uploader's videos) start higher.
struct ListBounds { int top = 66, y0 = 70; };
ListBounds listBounds;
const uint32_t kTilePalette[] = {color(0, 80, 239), color(216, 0, 115), color(96, 169, 23), color(250, 104, 0),
                                 color(0, 171, 169), color(162, 0, 37), color(106, 0, 255), color(100, 118, 135)};

struct PageFx {
    uint64_t key = ~0ull;
    int64_t enterMs = 0;
    float scroll = 0.f, velocity = 0.f;
    uint64_t lastUs = 0;
    bool positioned = false;  // the scroll has been placed once for this page (no slide-in from the top)
    bool glideReady = false;
    float glide[4]{};
    bool ringReady = false;  // Tiles style focus ring
    float ring[4]{};
    // Material: eased scroll and the focus change being animated.
    float tweenFrom = 0.f, tweenTo = 0.f;
    uint64_t tweenStartUs = 0;
    int focusCur = -2, focusPrev = -1;
    uint64_t focusStartUs = 0;
    uint64_t resetGen = 0;
    uint64_t windowGen = 0;
    std::vector<int> itemTops;
};
PageFx pageFx;

struct TileItem {
    const std::string* bvid;
    const std::string* title;
    std::string meta;
    int duration;
};

// Spring-damped vertical scroll toward `target` pixels.
int updateScroll(float target) {
    const uint64_t now = sceKernelGetSystemTimeWide();
    if (!pageFx.positioned) {
        // First frame of a page: start at the target. Tabs remember their selection, so animating
        // from the top would scroll through every row on the way (slow, and each row decodes a cover).
        pageFx.positioned = true;
        pageFx.scroll = target;
        pageFx.tweenTo = target;
        pageFx.velocity = 0.f;
        pageFx.lastUs = now;
        return static_cast<int>(target + 0.5f);
    }
    if (materialMotion) {
        // M2 moves without overshoot: retarget from the current position on the standard curve.
        if (target != pageFx.tweenTo) {
            pageFx.tweenFrom = pageFx.scroll;
            pageFx.tweenTo = target;
            pageFx.tweenStartUs = now;
        }
        const float e = mdStandard(motionProgress(pageFx.tweenStartUs, 250));
        pageFx.scroll = pageFx.tweenFrom + (pageFx.tweenTo - pageFx.tweenFrom) * e;
        return static_cast<int>(pageFx.scroll + 0.5f);
    }
    const float dt = pageFx.lastUs ? std::min(0.033f, static_cast<float>(now - pageFx.lastUs) / 1000000.0f) : 0.016f;
    pageFx.lastUs = now;
    pageFx.velocity += (190.0f * (target - pageFx.scroll) - 24.0f * pageFx.velocity) * dt;
    pageFx.scroll += pageFx.velocity * dt;
    if (std::fabs(target - pageFx.scroll) < 0.4f && std::fabs(pageFx.velocity) < 1.0f) {
        pageFx.scroll = target;
        pageFx.velocity = 0.f;
    } else {
        markAnimating(now);
    }
    return static_cast<int>(pageFx.scroll + 0.5f);
}

// Material focus elevation: how far card `index` is raised while focus moves to `selected`
// (-1: none). The newly focused card rises and the previous one settles over 280 ms.
float materialLift(int index, int selected) {
    if (selected != pageFx.focusCur) {
        // The first focus of a page appears at rest height without animating.
        pageFx.focusPrev = pageFx.focusCur;
        pageFx.focusStartUs = pageFx.focusCur == -2 ? 0 : motionNowUs();
        pageFx.focusCur = selected;
    }
    const float e = mdStandard(motionProgress(pageFx.focusStartUs, 280));
    if (index == pageFx.focusCur) return e;
    if (index == pageFx.focusPrev) return 1.f - e;
    return 0.f;
}

bool consumeWindowReset(const pspapp::WindowSync& sync) {
    if (sync.resetGen == pageFx.resetGen) return false;
    const uint64_t key = pageFx.key;
    const int64_t enterMs = pageFx.enterMs;
    pageFx = PageFx{};
    pageFx.key = key;
    pageFx.enterMs = enterMs;
    pageFx.resetGen = sync.resetGen;
    pageFx.windowGen = sync.shiftGen;
    return true;
}

void rebasePageFx(std::ptrdiff_t deltaItems, float deltaPx) {
    if (deltaPx != 0.f && pageFx.positioned) {
        pageFx.scroll = std::max(0.f, pageFx.scroll + deltaPx);
        pageFx.tweenFrom = std::max(0.f, pageFx.tweenFrom + deltaPx);
        pageFx.tweenTo = std::max(0.f, pageFx.tweenTo + deltaPx);
    }
    auto shiftFocus = [deltaItems](int& idx) {
        if (idx < 0) return;
        const std::ptrdiff_t shifted = static_cast<std::ptrdiff_t>(idx) + deltaItems;
        idx = shifted >= 0 ? static_cast<int>(shifted) : -1;
    };
    shiftFocus(pageFx.focusCur);
    shiftFocus(pageFx.focusPrev);
}

void syncFixedWindow(const pspapp::App& app, size_t columns, int rowPitch) {
    const auto& sync = app.windowSync();
    if (consumeWindowReset(sync)) return;
    if (!pageFx.positioned) {
        pageFx.windowGen = sync.shiftGen;
        return;
    }
    if (sync.shiftGen != pageFx.windowGen) {
        const std::ptrdiff_t cols = static_cast<std::ptrdiff_t>(std::max<size_t>(1, columns));
        const std::ptrdiff_t rows = sync.delta / cols;
        rebasePageFx(sync.delta, static_cast<float>(rows * rowPitch));
        pageFx.windowGen = sync.shiftGen;
    }
}

void syncVariableWindow(const pspapp::App& app, const std::vector<int>& curTops) {
    const auto& sync = app.windowSync();
    if (consumeWindowReset(sync)) {
        pageFx.itemTops = curTops;
        return;
    }
    if (!pageFx.positioned) {
        pageFx.windowGen = sync.shiftGen;
        pageFx.itemTops = curTops;
        return;
    }
    if (sync.shiftGen != pageFx.windowGen) {
        float deltaPx = 0.f;
        if (sync.shiftGen == pageFx.windowGen + 1 &&
            pspapp::windowVariableDeltaPx(sync.delta, pageFx.itemTops, curTops, deltaPx)) {
            rebasePageFx(sync.delta, deltaPx);
        } else {
            pageFx.positioned = false;
            pageFx.focusCur = -2;
            pageFx.focusPrev = -1;
        }
        pageFx.windowGen = sync.shiftGen;
    }
    pageFx.itemTops = curTops;
}

// Selected-row highlight: accent tint with an underline, as on the web design.
void drawSelection(int x, int y, int w, int h, int clipTop, int clipBottom) {
    const int top = std::max(y, clipTop), bottom = std::min(y + h, clipBottom);
    if (bottom <= top) return;
    blendRect(x, top, w, bottom - top, kPink, 56);
    if (y + h - 1 >= clipTop && y + h - 1 < clipBottom) fillRect(x, y + h - 1, w, 1, kPink);
}

// The highlight glides to its target instead of jumping.
void drawGlidingSelection(const float target[4]) {
    if (!pageFx.glideReady) { for (int k = 0; k < 4; ++k) pageFx.glide[k] = target[k]; pageFx.glideReady = true; }
    for (int k = 0; k < 4; ++k) {
        pageFx.glide[k] += (target[k] - pageFx.glide[k]) * 0.4f;
        if (std::fabs(target[k] - pageFx.glide[k]) < 0.5f) pageFx.glide[k] = target[k];
        else markAnimating();
    }
    drawSelection(static_cast<int>(pageFx.glide[0] + 0.5f), static_cast<int>(pageFx.glide[1] + 0.5f),
                  static_cast<int>(pageFx.glide[2] + 0.5f), static_cast<int>(pageFx.glide[3] + 0.5f),
                  listBounds.top, kListBottom);
}

void drawRow(int y, const TileItem& item, size_t index) {
    const int top = std::max(y, listBounds.top), bottom = std::min(y + kRowHeight, kListBottom);
    if (bottom <= top) return;
    drawCover(*item.bvid, 12, y + 2, 54, 30, false, top, bottom, kTilePalette[index % 8], false);
    drawText(74, y + 2, 0.7f, kText, *item.title, 388, false, top, bottom);
    drawText(74, y + 19, 0.42f, kTextDim, item.meta, 388, false, top, bottom);
}

// Draws `items` as list rows starting `topInset` pixels below the list origin.
void drawRowList(const std::vector<TileItem>& items, int topInset, int scroll) {
    for (size_t i = 0; i < items.size(); ++i) {
        const int y = listBounds.y0 + topInset + static_cast<int>(i) * kRowPitch - scroll;
        if (y >= kListBottom || y + kRowHeight <= listBounds.top) continue;
        drawRow(y, items[i], i);
    }
}

void drawVideoGrid(const pspapp::App& app) {
    const auto& cards = app.cards();
    std::vector<TileItem> items;
    items.reserve(cards.size());
    for (const auto& card : cards) {
        std::string meta = card.author;
        if (card.views > 0) meta += "  ·  " + formatCount(card.views);
        if (card.duration > 0) meta += "  ·  " + formatDuration(card.duration);
        items.push_back({&card.bvid, &card.title, std::move(meta), card.duration});
    }
    syncFixedWindow(app, 1, kRowPitch);
    const int selected = static_cast<int>(app.selection());
    const int scroll = updateScroll(std::max(0.f, static_cast<float>((selected - 2) * kRowPitch)));
    drawRowList(items, 0, scroll);
    if (app.focusArea() == pspapp::FocusArea::Content) {
        const float target[4] = {12.f, static_cast<float>(listBounds.y0 + selected * kRowPitch - scroll), 456.f,
                                 static_cast<float>(kRowHeight)};
        drawGlidingSelection(target);
    }
}

void drawMineTiles(const pspapp::App& app) {
    using namespace pspapp;
    const auto& auth = app.auth();
    const bool signedIn = auth.state == AuthState::SignedIn;
    const int selection = static_cast<int>(app.selection());
    const int scroll = updateScroll(std::max(0.f, static_cast<float>((selection - 2) * kRowPitch)));

    // Account row: accent square with a person icon, like a thumbnail.
    const int ay = listBounds.y0 - scroll;
    if (ay + kRowHeight > listBounds.top) {
        const int top = std::max(ay, listBounds.top), bottom = std::min(ay + kRowHeight, kListBottom);
        fillRect(12, top, 54, bottom - top, kTilePalette[0]);
        if (ay >= listBounds.top) drawLineIcon(IconUser, 12 + 16, ay + 6, 22, color(255, 255, 255));
        drawText(74, ay + 2, 0.7f, kText,
                 signedIn ? "账号 · " + (auth.name.empty() ? auth.mid : auth.name) : "账号 · 扫码登录",
                 388, false, top, bottom);
        drawText(74, ay + 19, 0.42f, kTextDim, authStateMessage(auth.state, app.preferences().confirmWithCircle),
                 388, false, top, bottom);
    }

    std::vector<TileItem> items;
    items.reserve(app.history().size() + app.later().size());
    for (const auto& entry : app.history())
        items.push_back({&entry.bvid, &entry.title, "历史 · " + entry.author + " · " + formatDuration(entry.duration),
                         entry.duration});
    for (const auto& entry : app.later())
        items.push_back({&entry.bvid, &entry.title, "稍后 · " + entry.author + " · " + formatDuration(entry.duration),
                         entry.duration});
    if (items.empty()) {
        drawText(12, listBounds.y0 + kRowPitch + 8, 0.7f, kText, "还没有本地记录", 440);
        drawText(12, listBounds.y0 + kRowPitch + 30, 0.5f, kTextDim, "播放后保存历史；详情页按 " BTN_SQUARE " 加入稍后观看。", 440);
    }
    drawRowList(items, kRowPitch, scroll);
    if (app.focusArea() == FocusArea::Content) {
        const float target[4] = {12.f, static_cast<float>(listBounds.y0 + selection * kRowPitch - scroll), 456.f,
                                 static_cast<float>(kRowHeight)};
        drawGlidingSelection(target);
    }
}

constexpr int kGridTop = 49, kGridBottom = 246, kGridY0 = 53;
constexpr int kTileX = 12, kTileW = 224, kTileH = 98, kPitchX = 228, kPitchY = 102;
constexpr int kAccountH = 50;
void fillClipped(int x, int y, int w, int h, uint32_t shade) {
    const int top = std::max(y, kGridTop), bottom = std::min(y + h, kGridBottom);
    if (bottom > top) fillRect(x, top, w, bottom - top, shade);
}

// Focus ring that glides to its target rectangle.
void drawRing(const float target[4]) {
    if (!pageFx.ringReady) { for (int k = 0; k < 4; ++k) pageFx.ring[k] = target[k]; pageFx.ringReady = true; }
    for (int k = 0; k < 4; ++k) {
        pageFx.ring[k] += (target[k] - pageFx.ring[k]) * 0.4f;
        if (std::fabs(target[k] - pageFx.ring[k]) < 0.5f) pageFx.ring[k] = target[k];
        else markAnimating();
    }
    const int x = static_cast<int>(pageFx.ring[0] + 0.5f), y = static_cast<int>(pageFx.ring[1] + 0.5f);
    const int w = static_cast<int>(pageFx.ring[2] + 0.5f), h = static_cast<int>(pageFx.ring[3] + 0.5f);
    fillClipped(x - 3, y - 3, w + 6, 2, kText);
    fillClipped(x - 3, y + h + 1, w + 6, 2, kText);
    fillClipped(x - 3, y - 3, 2, h + 6, kText);
    fillClipped(x + w + 1, y - 3, 2, h + 6, kText);
}

void drawVideoTile(int x, int y, const TileItem& item, size_t index) {
    const int top = std::max(y, kGridTop), bottom = std::min(y + kTileH, kGridBottom);
    if (bottom <= top) return;
    const uint32_t white = color(255, 255, 255);
    // The 16:9 cover is drawn taller than the tile and cropped by the clip rows.
    drawCover(*item.bvid, x, y - 10, kTileW, 118, false, top, bottom, kTilePalette[index % 8], false);
    if (item.duration > 0 && y + 4 >= kGridTop) {
        const std::string duration = formatDuration(item.duration);
        const int badge = static_cast<int>(duration.size()) * 6 + 8;
        blendRect(x + kTileW - badge - 4, y + 4, badge, 14, color(0, 0, 0), 170);
        drawText(x + kTileW - badge, y + 4, 0.42f, white, duration, badge, false, top, bottom);
    }
    const int stripTop = std::max(y + kTileH - 32, top);
    if (bottom > stripTop) blendRect(x, stripTop, kTileW, bottom - stripTop, color(0, 0, 0), 175);
    drawText(x + 6, y + kTileH - 31, 0.5f, white, *item.title, kTileW - 12, false, top, bottom);
    drawText(x + 6, y + kTileH - 16, 0.42f, color(200, 204, 214), item.meta, kTileW - 12, false, top, bottom);
}

// Draws `items` as a two-column tile grid starting `topInset` pixels below the grid origin.
void drawTileGrid(const std::vector<TileItem>& items, int selected, int topInset, int scroll) {
    for (size_t i = 0; i < items.size(); ++i) {
        const int x = kTileX + static_cast<int>(i % 2) * kPitchX;
        const int y = kGridY0 + topInset + static_cast<int>(i / 2) * kPitchY - scroll;
        if (y >= kGridBottom || y + kTileH <= kGridTop) continue;
        drawVideoTile(x, y, items[i], i);
    }
    if (selected >= 0 && static_cast<size_t>(selected) < items.size()) {
        const float target[4] = {static_cast<float>(kTileX + (selected % 2) * kPitchX),
                                 static_cast<float>(kGridY0 + topInset + (selected / 2) * kPitchY - scroll),
                                 static_cast<float>(kTileW), static_cast<float>(kTileH)};
        drawRing(target);
    }
}

void drawVideoGridTiles(const pspapp::App& app) {
    const auto& cards = app.cards();
    std::vector<TileItem> items;
    items.reserve(cards.size());
    for (const auto& card : cards) {
        std::string meta = card.author;
        if (card.views > 0) meta += "  ·  " + formatCount(card.views);
        items.push_back({&card.bvid, &card.title, std::move(meta), card.duration});
    }
    syncFixedWindow(app, 2, kPitchY);
    const bool focus = app.focusArea() == pspapp::FocusArea::Content;
    const int row = static_cast<int>(app.selection() / 2);
    const int scroll = updateScroll(std::max(0.f, static_cast<float>(row * kPitchY - 100)));
    drawTileGrid(items, focus ? static_cast<int>(app.selection()) : -1, 0, scroll);
}

void drawMineGrid(const pspapp::App& app) {
    using namespace pspapp;
    const auto& auth = app.auth();
    const bool signedIn = auth.state == AuthState::SignedIn;
    const size_t selection = app.selection();
    const bool focus = app.focusArea() == FocusArea::Content;
    constexpr int inset = kAccountH + 4;
    const int entryRow = selection ? static_cast<int>((selection - 1) / 2) : 0;
    const int scroll = updateScroll(selection ? std::max(0.f, static_cast<float>(inset + entryRow * kPitchY - 100)) : 0.f);

    // Account tile.
    const int ay = kGridY0 - scroll;
    const uint32_t white = color(255, 255, 255);
    if (ay + kAccountH > kGridTop) {
        const int top = std::max(ay, kGridTop), bottom = std::min(ay + kAccountH, kGridBottom);
        fillRect(kTileX, top, 2 * kPitchX - 4, bottom - top, kTilePalette[0]);
        drawText(kTileX + 10, ay + 7, 0.7f, white,
                 signedIn ? "账号 · " + (auth.name.empty() ? auth.mid : auth.name) : "账号 · 扫码登录",
                 2 * kPitchX - 24, false, top, bottom);
        drawText(kTileX + 10, ay + 29, 0.5f, color(220, 228, 250),
                 authStateMessage(auth.state, app.preferences().confirmWithCircle), 2 * kPitchX - 24, false, top, bottom);
    }

    std::vector<TileItem> items;
    items.reserve(app.history().size() + app.later().size());
    for (const auto& entry : app.history())
        items.push_back({&entry.bvid, &entry.title, "历史 · " + entry.author, entry.duration});
    for (const auto& entry : app.later())
        items.push_back({&entry.bvid, &entry.title, "稍后 · " + entry.author, entry.duration});
    if (items.empty()) {
        drawText(kTileX, kGridY0 + inset + 12, 0.7f, kText, "还没有本地记录", 440);
        drawText(kTileX, kGridY0 + inset + 38, 0.5f, kTextDim, "播放后保存历史；详情页按 " BTN_SQUARE " 加入稍后观看。", 440);
    }
    drawTileGrid(items, focus && selection ? static_cast<int>(selection) - 1 : -1, inset, scroll);
    if (focus && selection == 0) {
        const float target[4] = {static_cast<float>(kTileX), static_cast<float>(ay),
                                 static_cast<float>(2 * kPitchX - 4), static_cast<float>(kAccountH)};
        drawRing(target);
    }
}

// One row of the Metro-style search page: coloured block (icon or rank), title, note.
void drawInfoRow(int y, uint32_t block, int icon, const char* rank, const std::string& title, const std::string& note) {
    const int top = std::max(y, listBounds.top), bottom = std::min(y + kRowHeight, kListBottom);
    if (bottom <= top) return;
    fillRect(12, top, 54, bottom - top, block);
    if (icon >= 0 && y >= listBounds.top && y + kRowHeight <= kListBottom)
        drawLineIcon(icon, 12 + 16, y + 6, 22, color(255, 255, 255));
    if (rank) drawText(12, y + 8, 0.7f, color(255, 255, 255), rank, 54, true, top, bottom);
    drawText(74, y + (note.empty() ? 9 : 2), 0.7f, kText, title, 388, false, top, bottom);
    if (!note.empty()) drawText(74, y + 19, 0.42f, kTextDim, note, 388, false, top, bottom);
}

// Search tab in the Metro style: the content starts below the title and pivot row.
void drawSearchMetro(const pspapp::App& app) {
    using namespace pspapp;
    const std::string confirm = app.preferences().confirmButton();
    const bool focus = app.focusArea() == FocusArea::Content;
    const int selection = static_cast<int>(app.selection());
    auto highlight = [&](int scroll, int inset) {
        if (!focus) return;
        const float target[4] = {12.f, static_cast<float>(listBounds.y0 + inset + selection * kRowPitch - scroll), 456.f,
                                 static_cast<float>(kRowHeight)};
        drawGlidingSelection(target);
    };
    if (app.searchView() == SearchView::History) {
        const auto& history = app.searchHistory();
        drawText(12, listBounds.y0 - 2, 0.42f, kTextDim, "最近搜索 · 仅保存在本机", 440);
        constexpr int inset = 18;
        const int scroll = updateScroll(std::max(0.f, static_cast<float>((selection - 2) * kRowPitch)));
        if (history.empty()) {
            drawText(12, listBounds.y0 + inset + 6, 0.7f, kText, "还没有搜索历史", 440);
            drawText(12, listBounds.y0 + inset + 30, 0.5f, kTextDim,
                     BTN_SQUARE " 输入关键词，或 " + std::string(app.preferences().backButton()) + " 返回查看热搜", 440);
            return;
        }
        for (size_t i = 0; i < history.size() && i < 8; ++i)
            drawInfoRow(listBounds.y0 + inset + static_cast<int>(i) * kRowPitch - scroll, kTilePalette[3], IconClock, nullptr,
                        history[i], "");
        highlight(scroll, inset);
        return;
    }
    if (app.searchView() == SearchView::Landing) {
        const auto& topics = app.searchTopics();
        const int scroll = updateScroll(std::max(0.f, static_cast<float>((selection - 2) * kRowPitch)));
        std::string preview;
        for (size_t i = 0; i < app.searchHistory().size() && i < 2; ++i) {
            if (!preview.empty()) preview += "  ·  ";
            preview += app.searchHistory()[i];
        }
        drawInfoRow(listBounds.y0 - scroll, kTilePalette[7], IconSearch, nullptr, "搜索视频", "按 " + confirm + " 输入关键词");
        drawInfoRow(listBounds.y0 + kRowPitch - scroll, kTilePalette[3], IconClock, nullptr, "历史",
                    preview.empty() ? "暂无记录 · " + confirm + " 查看" : preview);
        if (topics.empty()) {
            const int y = listBounds.y0 + 2 * kRowPitch - scroll;
            drawText(12, y + 6, 0.7f, kTextDim, app.busy() ? "正在载入热搜…" : "热搜暂不可用", 440, false, listBounds.top, kListBottom);
            drawText(12, y + 28, 0.5f, kTextDim, BTN_SQUARE " 仍可输入关键词搜索", 440, false, listBounds.top, kListBottom);
        }
        for (size_t i = 0; i < topics.size(); ++i) {
            char rank[16];
            std::snprintf(rank, sizeof(rank), "%02u", static_cast<unsigned>(i + 1));
            drawInfoRow(listBounds.y0 + static_cast<int>(i + 2) * kRowPitch - scroll, i < 3 ? kTilePalette[1] : kTilePalette[7],
                        -1, rank, topics[i].title, "");
        }
        highlight(scroll, 0);
        return;
    }
    // Results with nothing to list: the keyword line plus the reason.
    drawText(12, listBounds.y0 - 2, 0.5f, app.searchError().empty() ? kTextDim : kPink,
             app.searchError().empty() ? "关键词：" + app.query() : app.searchError() + " · " BTN_TRIANGLE " 重试", 380);
    drawText(12, listBounds.y0 + 24, 0.7f, kText, app.busy() ? "正在搜索…" :
             app.searchError().empty() ? ("没有找到相关" + std::string(pspapp::searchTypeLabel(app.searchType()))) : "搜索未完成", 440);
    drawWrapped(12, listBounds.y0 + 50, 0.5f, kTextDim,
                app.searchError().empty() ? BTN_SQUARE " 修改关键词，" + std::string(app.preferences().backButton()) + " 返回搜索"
                                          : app.searchError(), 440, 3, 16);
}

// ---- Video lists inside Browse pages (an uploader's videos, favourites, history, ...) ----------
// These use the same row or tile design as the home and search lists of each style.
std::string browseVideoMeta(const pspapp::BrowseItem& item) {
    std::string meta = item.subtitle;
    if (item.duration > 0) meta += (meta.empty() ? "" : "  ·  ") + formatDuration(item.duration);
    return meta;
}

// Classic: cover on the left, two-line title, author and length, like the search results.
void drawBrowseVideosClassic(const pspapp::App& app) {
    const auto& page = app.browsePage();
    drawText(12, 3, 0.9f, kText, page.title, 456);
    fillRect(12, 26, 456, 1, kLine);
    syncFixedWindow(app, 1, 0);
    const size_t total = page.items.size();
    const size_t first = app.browseSelection() > 1 ? app.browseSelection() - 1 : 0;
    for (size_t index = first; index < total; ++index) {
        const int y = 35 + static_cast<int>(index - first) * 65;
        if (y + 56 > 246) break;
        const bool selected = index == app.browseSelection();
        if (selected) fillRect(6, y + 2, 2, 52, kPink);

        const auto& item = page.items[index];
        drawCover(item.bvid, 12, y, 100, 56);
        drawWrapped(120, y, 0.7f, selected ? kPink : kText, item.title, 348, 2, 18);
        drawText(120, y + 40, 0.5f, kTextDim, browseVideoMeta(item), 348);
    }
}

// Material Design 2: colored App Bar + elevated 4dp video list cards.
void drawBrowseVideosMaterial(const pspapp::App& app) {
    const auto& page = app.browsePage();
    drawMaterialAppBar(0, kWidth, 28, kMatAppBar);
    drawText(12, 5, 0.9f, kMatOnAppBar, page.title, 456);
    syncFixedWindow(app, 1, 0);
    const size_t total = page.items.size();
    const size_t first = app.browseSelection() > 1 ? app.browseSelection() - 1 : 0;
    for (size_t index = first; index < total; ++index) {
        const int y = 35 + static_cast<int>(index - first) * 70;
        if (y + 64 > 246) break;
        const bool selected = index == app.browseSelection();
        drawMaterialCardLift(12, y, 456, 64, 4,
                             materialLift(static_cast<int>(index), static_cast<int>(app.browseSelection())));
        const auto& item = page.items[index];
        drawCover(item.bvid, 18, y + 4, 100, 56);
        drawWrapped(126, y + 5, 0.7f, selected ? kPink : kText, item.title, 334, 2, 18);
        drawText(126, y + 44, 0.5f, kTextDim, browseVideoMeta(item), 334);
    }
}

std::vector<TileItem> browseTileItems(const pspapp::BrowsePage& page) {
    std::vector<TileItem> items;
    items.reserve(page.items.size());
    for (const auto& item : page.items) items.push_back({&item.bvid, &item.title, browseVideoMeta(item), item.duration});
    return items;
}

// Tiles: the two-column cover grid of the home tab.
void drawBrowseVideosTiles(const pspapp::App& app) {
    const auto& page = app.browsePage();
    drawText(12, 3, 0.9f, kText, page.title, 456);
    fillRect(12, 26, 456, 1, kLine);
    syncFixedWindow(app, 2, kPitchY);
    const auto items = browseTileItems(page);
    const int selected = static_cast<int>(app.browseSelection());
    const int scroll = updateScroll(std::max(0.f, static_cast<float>(selected / 2 * kPitchY - 100)));
    drawTileGrid(items, selected, 0, scroll);
}

// Metro: a title and the list rows of the home tabs.
void drawBrowseVideosMetro(const pspapp::App& app) {
    const auto& page = app.browsePage();
    listBounds = {46, 50};
    drawStatusBar();
    drawTitleText(10, 5, kText, page.title, 400);
    syncFixedWindow(app, 1, kRowPitch);
    const auto items = browseTileItems(page);
    const int selected = static_cast<int>(app.browseSelection());
    const int scroll = updateScroll(std::max(0.f, static_cast<float>((selected - 2) * kRowPitch)));
    drawRowList(items, 0, scroll);
    const float target[4] = {12.f, static_cast<float>(listBounds.y0 + selected * kRowPitch - scroll), 456.f,
                             static_cast<float>(kRowHeight)};
    drawGlidingSelection(target);
}

// ---- Comment lists --------------------------------------------------------------------------
// Video comments and reply threads in all home styles. Rows are collapsed to two lines;
// the selected one expands in place (see comment_layout.hpp) and shows reply previews. The action
// menu is a card over the list. Navigation and data stay in App; this is drawing and layout only.
enum class CommentStyle { Classic, Tiles, Metro, Material };

CommentStyle commentStyle(const pspapp::App& app) {
    return app.preferences().shellLayout() ? CommentStyle::Material
         : app.preferences().metro() ? CommentStyle::Metro
         : app.preferences().tileHome() ? CommentStyle::Tiles : CommentStyle::Classic;
}

struct CommentView {
    std::string author, time, message;
    int like = 0, replies = 0;
    bool liked = false, top = false, uploader = false;
    std::vector<pspapp::ReplyPreview> preview;
};

std::vector<CommentView> commentViews(const pspapp::App& app) {
    std::vector<CommentView> views;
    if (app.screen() == pspapp::Screen::Comments) {
        for (const auto& c : app.comments()) {
            CommentView v;
            v.author = c.author; v.time = c.time; v.message = c.message; v.like = c.like;
            v.replies = c.replies; v.liked = c.action == 1; v.top = c.top; v.uploader = c.uploader;
            v.preview = c.preview;
            views.push_back(std::move(v));
        }
    } else {
        for (const auto& item : app.browsePage().items) {
            CommentView v;
            v.author = item.comment.author.empty() ? item.title : item.comment.author;
            v.message = item.comment.message.empty() ? item.text : item.comment.message;
            v.like = item.comment.likes;
            v.replies = app.browsePage().request.kind == pspapp::BrowseKind::Replies ? 0 : item.comment.replies;
            v.liked = item.comment.action == 1;
            views.push_back(std::move(v));
        }
    }
    return views;
}

struct CommentGeom { int top, bottom, x, width; };

CommentGeom commentGeom(const pspapp::App& app) {
    const bool thread = app.screen() == pspapp::Screen::Browse;
    switch (commentStyle(app)) {
        case CommentStyle::Metro: return {thread ? 50 : 70, 246, 50, 412};
        case CommentStyle::Tiles: return {32, 246, 20, 440};
        case CommentStyle::Material: return {thread ? 36 : 52, 246, 54, 404};
        default: return {thread ? 34 : 48, 246, 12, 450};
    }
}

struct CommentLayoutInfo {
    pspapp::CommentLayout layout;
    size_t rows = 0;
};

struct CommentRenderCache {
    uint64_t pageKey = 0;
    uint32_t contentVersion = 0;
    int bodySize = 0;
    int geomWidth = 0;
    bool valid = false;
    std::vector<CommentView> views;
    std::vector<pspapp::CommentRowSpec> specs;
    int lastSelected = -1;
    bool lastExpanded = false;
    int lastInner = -1;
    int lastGeomTop = 0;
    int lastGeomBottom = 0;
    CommentLayoutInfo info;

    void clear() {
        *this = CommentRenderCache{};
        std::vector<CommentView>().swap(views);
        std::vector<pspapp::CommentRowSpec>().swap(specs);
    }
};

CommentRenderCache commentCache;

const CommentRenderCache& cachedComments(const pspapp::App& app, const CommentGeom& geom) {
    const uint64_t key = app.pageKey();
    const uint32_t ver = app.commentContentVersion();
    const int bodySize = app.preferences().bodySize;
    if (!commentCache.valid || commentCache.pageKey != key ||
        commentCache.contentVersion != ver || commentCache.bodySize != bodySize ||
        commentCache.geomWidth != geom.width) {
        commentCache.views = commentViews(app);
        commentCache.specs.clear();
        commentCache.specs.reserve(commentCache.views.size());
        for (const auto& v : commentCache.views) {
            commentCache.specs.push_back(
                {std::max<int>(1, static_cast<int>(textLines(v.message, bodySize, geom.width).size())),
                 static_cast<int>(std::min<size_t>(v.preview.size(), 2)), v.replies});
        }
        commentCache.pageKey = key;
        commentCache.contentVersion = ver;
        commentCache.bodySize = bodySize;
        commentCache.geomWidth = geom.width;
        commentCache.lastSelected = -1;
        commentCache.valid = true;
    }
    const int selected = commentCache.specs.empty()
        ? 0
        : std::min<int>(app.commentSelectedRow(), static_cast<int>(commentCache.specs.size()) - 1);
    const bool expanded = app.commentExpanded() &&
        selected < static_cast<int>(commentCache.views.size());
    const int inner = app.commentInner();
    if (commentCache.lastSelected != selected || commentCache.lastExpanded != expanded ||
        commentCache.lastInner != inner || commentCache.lastGeomTop != geom.top ||
        commentCache.lastGeomBottom != geom.bottom) {
        pspapp::CommentLayoutParams params;
        params.lineHeight = bodySize + 4;
        params.viewportHeight = geom.bottom - geom.top;
        params.selected = selected;
        params.expanded = expanded;
        params.inner = inner;
        commentCache.info.rows = commentCache.specs.size();
        commentCache.info.layout = pspapp::layoutComments(commentCache.specs, params);
        commentCache.lastSelected = selected;
        commentCache.lastExpanded = expanded;
        commentCache.lastInner = inner;
        commentCache.lastGeomTop = geom.top;
        commentCache.lastGeomBottom = geom.bottom;
    }
    return commentCache;
}

std::string withEllipsis(std::string line) {
    size_t n = line.size();
    while (n > 0 && (static_cast<unsigned char>(line[n - 1]) & 0xC0) == 0x80) --n;
    if (n > 0) --n;
    line.resize(n);
    return line + "…";
}

uint32_t avatarShade(const std::string& name) {
    unsigned hash = 7;
    for (unsigned char c : name) hash = hash * 31 + c;
    return kTilePalette[hash % 8];
}

void drawDetailTabs(const pspapp::App& app, int activeTab) {
    using namespace pspapp;
    const VideoDetailView* detail = app.parentDetail();
    const bool hasCol = detail && !detail->collection.episodes.empty();
    const std::string tabs[3] = {hasCol ? "合集" : "操作", "详情", "评论"};
    const bool mat = app.preferences().shellLayout();
    const uint32_t activeCol = mat ? kMatOnAppBar : kText;
    const uint32_t dimCol = mat ? ((kMatOnAppBar & 0x00ffffffu) | 0x99000000u) : kTextDim;
    const uint32_t indicatorCol = mat ? kMatOnAppBar : kPink;

    if (mat) {
        drawMaterialAppBar(0, kWidth, 28, kMatAppBar);
    } else {
        fillRect(12, 26, 456, 1, kLine);
    }

    int x = 12;
    const int labelY = mat ? 5 : 4;
    const int iconY = mat ? 8 : 7;
    drawText(x, iconY, 0.5f, activeTab > 0 ? activeCol : dimCol, BTN_L, 20);
    x += bitmapMeasure(BTN_L, 12) + 8;

    for (int i = 0; i < 3; ++i) {
        const bool active = i == activeTab;
        const int w = bitmapMeasure(tabs[i], 16);
        drawText(x, labelY, 0.9f, active ? activeCol : dimCol, tabs[i], w + 8);
        if (active) {
            fillRect(x, mat ? 25 : 24, w, mat ? 3 : 2, indicatorCol);
        }
        x += w + 16;
    }

    drawText(x - 6, iconY, 0.5f, activeTab < 2 ? activeCol : dimCol, BTN_R, 20);
    x += bitmapMeasure(BTN_R, 12) + 4;

    if (activeTab == 0 && hasCol && !detail->collection.title.empty() && x + 20 < 468) {
        drawText(x, iconY, 0.5f, dimCol, detail->collection.title, 468 - x);
    }
}

void drawCommentHeader(const pspapp::App& app, CommentStyle style) {
    using namespace pspapp;
    const bool thread = app.screen() == Screen::Browse;
    const Locale locale = app.preferences().locale;
    const std::string title = thread && app.browsePage().request.kind == BrowseKind::Replies
        ? text(TextId::comments_replies_title, locale) : text(TextId::comments_title, locale);
    if (!thread) {
        drawDetailTabs(app, 2);
        if (style == CommentStyle::Metro) {
            drawText(12, 46, 0.9f, kText, "热门", 80);
            fillRect(12, 63, bitmapMeasure("热门", 16), 1, kPink);
            drawText(64, 50, 0.5f, kTextDim, app.detail().card.title, 400);
        } else if (style == CommentStyle::Material) {
            fillRounded(12, 32, 42, 17, 4, kMatPrimaryContainer);
            drawText(12, 35, 0.5f, kMatOnPrimaryContainer, "热门", 42, true);
            drawText(62, 34, 0.5f, kTextDim, app.detail().card.title, 404);
        } else if (style == CommentStyle::Classic) {
            drawText(12, 30, 0.5f, kPink, "热门", 48);
            drawText(75, 30, 0.5f, kTextDim, app.detail().card.title, 390);
        }
        return;
    }
    if (style == CommentStyle::Metro) {
        drawStatusBar();
        drawTitleText(10, 5, kText, lowered(title), 400);
    } else if (style == CommentStyle::Tiles) {
        drawText(12, 4, 0.9f, kText, title, 200);
        fillRect(12, 24, bitmapMeasure(title, 16), 1, kPink);
    } else if (style == CommentStyle::Material) {
        drawMaterialAppBar(0, kWidth, 28, kMatAppBar);
        drawText(12, 5, 0.9f, kMatOnAppBar, app.browsePage().title, 350);
    } else {
        drawText(12, 3, 0.9f, kText, app.browsePage().title, 350);
        fillRect(12, 26, 456, 1, kLine);
    }
}

void drawCommentRow(const pspapp::App& app, CommentStyle style, const CommentView& view, int y, int height,
                    bool selected, bool open, int visibleBody, int inner, int maxInner, const CommentGeom& g) {
    using namespace pspapp;
    const int top = std::max(y, g.top), bottom = std::min(y + height, g.bottom);
    if (bottom <= top) return;
    const uint32_t white = color(255, 255, 255), soft = color(214, 224, 252);
    const bool filled = style == CommentStyle::Tiles && selected;
    const int bodySize = app.preferences().bodySize, lineHeight = bodySize + 4;
    if (style == CommentStyle::Tiles) fillClipped(12, y + 1, 456, height - 2, filled ? kTilePalette[0] : kPanelRaised);
    if (style == CommentStyle::Material) {
        drawMaterialCard(12, y + 1, 456, height - 4, 4, selected, g.top, g.bottom);
        if (y + 5 >= g.top && y + 33 <= g.bottom) {
            drawDisc(32, y + 19, 13, avatarShade(view.author));
            size_t pos = 0;
            const uint32_t cp = bitmapNext(view.author, pos);
            std::string initial = cp < 0x80 ? std::string(1, static_cast<char>(cp)) : view.author.substr(0, pos);
            drawText(19, y + 11, 0.9f, white, initial, 26, true);
        }
    }
    if (style == CommentStyle::Classic) {
        if (selected) fillClipped(6, y + 2, 2, height - 6, kPink);
        if (y + height - 3 >= g.top && y + height - 3 < g.bottom) fillRect(12, y + height - 3, 456, 1, kLine);
    }
    if (style == CommentStyle::Metro && y + 2 >= g.top && y + 32 <= g.bottom) {
        fillRect(12, y + 2, 30, 30, avatarShade(view.author));
        size_t pos = 0;
        const uint32_t cp = bitmapNext(view.author, pos);
        std::string initial;
        if (cp < 0x80) initial = std::string(1, static_cast<char>(cp));
        else initial = view.author.substr(0, pos);
        drawText(12, y + 8, 0.9f, white, initial, 30, true);
    }
    const uint32_t dim = filled ? soft : kTextDim;
    const uint32_t author = view.uploader ? (filled ? white : kPink)
        : (filled || style == CommentStyle::Metro || style == CommentStyle::Material ? (filled ? white : kText) : kTextDim);
    const std::string name = (view.top ? std::string(text(TextId::comment_pinned, app.preferences().locale)) + " · " : std::string()) + view.author;
    const int nameWidth = bitmapMeasure(name, 12);
    drawText(g.x, y + kCommentPadTop - 2, 0.42f, author, name, 200, false, top, bottom);
    std::string meta = view.time;
    if (view.replies > 0 && !open)
        meta += (meta.empty() ? "" : "  ·  ") + formatText(TextId::comment_replies_count, app.preferences().locale,
                                                           {{"count", std::to_string(view.replies)}});
    drawText(g.x + std::min(nameWidth, 160) + 12, y + kCommentPadTop - 2, 0.42f, dim, meta, 200, false, top, bottom);
    const std::string likes = "♥ " + formatCount(static_cast<uint64_t>(std::max(0, view.like)));
    drawText(468 - bitmapMeasure(likes, 12) - 6, y + kCommentPadTop - 2, 0.42f,
             view.liked ? (filled ? white : kPink) : dim, likes, 80, false, top, bottom);

    const auto lines = textLines(view.message, bodySize, g.width);
    const int bodyY = y + kCommentPadTop + kCommentHeader;
    const uint32_t bodyShade = filled ? white : kText;
    int drawn = 0;
    if (open) {
        for (int i = 0; i < visibleBody && inner + i < static_cast<int>(lines.size()); ++i, ++drawn)
            drawText(g.x, bodyY + i * lineHeight, 0.7f, bodyShade, lines[inner + i], g.width, false, top, bottom);
        if (maxInner > 0) {  // scroll position inside a long comment
            const int track = visibleBody * lineHeight;
            const int thumb = std::max(8, track * visibleBody / static_cast<int>(lines.size()));
            const int at = maxInner ? (track - thumb) * inner / maxInner : 0;
            fillClipped(472, bodyY, 2, track, filled ? soft : kLine);
            fillClipped(472, bodyY + at, 2, thumb, filled ? white : kPink);
        }
    } else {
        for (int i = 0; i < 2 && i < static_cast<int>(lines.size()); ++i, ++drawn) {
            const bool cut = i == 1 && lines.size() > 2;
            drawText(g.x, bodyY + i * lineHeight, 0.7f, bodyShade, cut ? withEllipsis(lines[i]) : lines[i], g.width, false, top, bottom);
        }
    }
    if (open && (!view.preview.empty() || view.replies > 0)) {
        int ey = bodyY + std::max(1, drawn) * lineHeight + 2;
        const int previews = static_cast<int>(std::min<size_t>(view.preview.size(), 2));
        if (previews) fillClipped(g.x, ey, 2, previews * kCommentPreviewLine, dim);
        for (int i = 0; i < previews; ++i)
            drawText(g.x + 8, ey + i * kCommentPreviewLine, 0.42f, dim,
                     view.preview[i].author + "：" + view.preview[i].message, g.width - 10, false, top, bottom);
        if (view.replies > 0)
            drawText(g.x + 8, ey + previews * kCommentPreviewLine + 1, 0.42f, filled ? white : kPink,
                     formatText(TextId::comment_view_replies, app.preferences().locale,
                                {{"count", std::to_string(view.replies)}}), g.width - 10, false, top, bottom);
    }
}

// Action card over the list: reply, like, replies, more.
void drawCommentMenu(const pspapp::App& app, CommentStyle style, const CommentView& view) {
    using namespace pspapp;
    const Locale locale = app.preferences().locale;
    const uint32_t white = color(255, 255, 255);
    blendRect(0, 0, kWidth, 247, color(0, 0, 0), 170);
    const int cardX = 40, cardY = 60, cardW = 400, cardH = 132;
    const bool mat = style == CommentStyle::Material;
    if (mat) {
        fillRounded(cardX + 2, cardY + 4, cardW, cardH, shellRadius(4), kMatShadowStrong);
        drawMaterialOutlinedRect(cardX, cardY, cardW, cardH, 4, kLine, kPanel);
        drawDisc(cardX + 27, cardY + 27, 15, avatarShade(view.author));
    } else {
        fillRect(cardX, cardY, cardW, cardH, style == CommentStyle::Classic ? kPanel : kPanelRaised);
        if (style == CommentStyle::Classic) {
            fillRect(cardX, cardY, cardW, 1, kLine); fillRect(cardX, cardY + cardH - 1, cardW, 1, kLine);
            fillRect(cardX, cardY, 1, cardH, kLine); fillRect(cardX + cardW - 1, cardY, 1, cardH, kLine);
        }
        fillRect(cardX, cardY, cardW, 2, kPink);
        fillRect(cardX + 12, cardY + 12, 30, 30, avatarShade(view.author));
    }
    size_t pos = 0;
    const uint32_t cp = bitmapNext(view.author, pos);
    drawText(cardX + 12, cardY + 18, 0.9f, white, cp < 0x80 ? std::string(1, static_cast<char>(cp)) : view.author.substr(0, pos), 30, true);
    drawText(cardX + 50, cardY + 11, 0.5f, kText, view.author, 330);
    drawText(cardX + 50, cardY + 27, 0.42f, kTextDim, view.message, 330);

    const auto tiles = app.commentMenuTiles();
    const int gap = mat ? 8 : 4, count = static_cast<int>(tiles.size());
    const int tileW = (cardW - 24 - gap * (count - 1)) / count, tileY = cardY + 58, tileH = 62;
    for (int i = 0; i < count; ++i) {
        const int x = cardX + 12 + i * (tileW + gap);
        int icon = IconReply;
        uint32_t shade = kTilePalette[0];
        const char* label = text(TextId::comment_tile_reply, locale);
        switch (tiles[i]) {
            case App::CommentTile::Reply: break;
            case App::CommentTile::Like:
                icon = IconHeart; shade = kTilePalette[1];
                label = text(view.liked ? TextId::comment_tile_unlike : TextId::comment_tile_like, locale);
                break;
            case App::CommentTile::Replies: icon = IconList; shade = kTilePalette[4]; label = text(TextId::comment_tile_replies, locale); break;
            case App::CommentTile::More: icon = IconMore; shade = kTilePalette[7]; label = text(TextId::comment_tile_more, locale); break;
        }
        const bool selected = i == app.commentMenuIndex();
        if (mat) {
            if (selected) fillRounded(x, tileY + 2, tileW, tileH, shellRadius(4), kMatShadowStrong);
            fillRounded(x, tileY, tileW, tileH, shellRadius(4), selected ? kPink : kPanelRaised);
            const uint32_t ink = selected ? kMatOnPrimary : kText;
            drawLineIcon(icon, x + (tileW - 26) / 2, tileY + 8, 26, ink);
            drawText(x + 2, tileY + 40, 0.5f, ink, label, tileW - 4, true);
        } else {
            fillRect(x, tileY, tileW, tileH, shade);
            drawLineIcon(icon, x + (tileW - 26) / 2, tileY + 8, 26, white);
            drawText(x + 2, tileY + 40, 0.5f, white, label, tileW - 4, true);
            if (selected) {
                fillRect(x - 3, tileY - 3, tileW + 6, 2, white); fillRect(x - 3, tileY + tileH + 1, tileW + 6, 2, white);
                fillRect(x - 3, tileY - 3, 2, tileH + 6, white); fillRect(x + tileW + 1, tileY - 3, 2, tileH + 6, white);
            }
        }
    }
}

void drawCommentList(const pspapp::App& app) {
    using namespace pspapp;
    const CommentStyle style = commentStyle(app);
    drawCommentHeader(app, style);
    const CommentGeom geom = commentGeom(app);
    const CommentRenderCache& cached = cachedComments(app, geom);
    const auto& views = cached.views;
    const CommentLayoutInfo& info = cached.info;
    const Locale locale = app.preferences().locale;
    listBounds.top = geom.top;
    if (views.empty() && !(app.screen() == Screen::Browse && app.browsePage().hasMore)) {
        const bool failed = app.screen() == Screen::Browse && app.browseError();
        drawText(geom.x, geom.top + 20, 0.7f, kTextDim,
                 app.busy() ? text(TextId::comment_loading, locale)
                 : failed ? errorMessage(app.browseError()) : text(TextId::comment_empty, locale), 440);
        return;
    }
    syncVariableWindow(app, info.layout.top);
    const int scroll = updateScroll(static_cast<float>(info.layout.scrollTarget));
    const int selected = info.rows ? std::min<int>(app.commentSelectedRow(), static_cast<int>(info.rows) - 1) : 0;
    const bool focus = app.focusArea() == FocusArea::Content;
    if (style == CommentStyle::Metro && focus && info.rows) {  // behind the rows, so the avatar keeps its colour
        const float target[4] = {12.f, static_cast<float>(geom.top + info.layout.top[selected] - scroll), 456.f,
                                 static_cast<float>(info.layout.height[selected])};
        drawGlidingSelection(target);
    }
    for (size_t i = 0; i < info.rows; ++i) {
        const int y = geom.top + info.layout.top[i] - scroll, height = info.layout.height[i];
        if (y >= geom.bottom || y + height <= geom.top) continue;
        const bool isSelected = focus && static_cast<int>(i) == selected;

        const bool open = isSelected && app.commentExpanded();
        drawCommentRow(app, style, views[i], y, height, isSelected, open, info.layout.visibleBody, app.commentInner(),
                       info.layout.maxInner, geom);
    }
    if (app.commentMenuOpen() && static_cast<size_t>(selected) < views.size()) drawCommentMenu(app, style, views[selected]);
}

// Video detail as tiles: cover, title block, four action tiles and a strip of part tiles.
void drawDetailTiles(const pspapp::App& app) {
    using namespace pspapp;
    const auto& detail = app.detail();
    const uint32_t white = color(255, 255, 255), softWhite = color(228, 232, 240);
    drawDetailTabs(app, 1);

    drawCover(detail.card.bvid, 12, 32, 224, 126, true, 0, kHeight, kTilePalette[4]);
    drawWrapped(244, 30, 0.7f, kText, detail.card.title, 224, 3, 18);
    drawText(244, 88, 0.5f, kPink, "UP " + detail.card.author, 224);
    drawText(244, 104, 0.5f, kTextDim,
             formatCount(detail.card.views) + " 播放 · " + formatCount(detail.danmaku) + " 弹幕", 224);
    drawWrapped(244, 124, 0.45f, kTextDim, detail.description.empty() ? "暂无简介" : detail.description,
                224, 2, 14);

    const std::string confirm = app.preferences().confirmButton();
    struct Action { uint32_t shade; std::string label; std::string note; };
    const Action actions[] = {
        {kTilePalette[0], confirm + (app.detailStartMs() > 0 ? " 继续" : " 播放"), formatCount(detail.like) + " 赞"},
        {kTilePalette[4], BTN_R " 评论", formatCount(detail.coin) + " 投币"},
        {app.currentIsLater() ? kTilePalette[2] : kTilePalette[3], app.currentIsLater() ? BTN_SQUARE " 已稍后" : BTN_SQUARE " 稍后",
         formatCount(detail.favorite) + " 收藏"},
        {kTilePalette[6], BTN_TRIANGLE " UP主", detail.card.author}};
    for (int i = 0; i < 4; ++i) {
        const int x = 12 + i * 114;
        fillRect(x, 164, 110, 44, actions[i].shade);
        drawText(x + 8, 168, 0.7f, white, actions[i].label, 94);
        drawText(x + 8, 190, 0.45f, softWhite, actions[i].note, 94);
    }

    // Part tiles: three at a time, the selected one centred when possible.
    if (detail.pages.empty()) return;
    const size_t count = detail.pages.size();
    size_t first = app.detailPart() > 0 ? app.detailPart() - 1 : 0;
    if (count > 3 && first + 3 > count) first = count - 3;
    if (count <= 3) first = 0;
    for (size_t i = 0; i < 3 && first + i < count; ++i) {
        const size_t index = first + i;
        const int x = 12 + static_cast<int>(i) * 152;
        const bool selected = index == app.detailPart();
        fillRect(x, 208, 148, 36, selected ? kTilePalette[0] : kPanelRaised);
        drawText(x + 8, 211, 0.5f, selected ? white : kText,
                 "P" + std::to_string(index + 1) + "  " + detail.pages[index].title, 132);
        drawText(x + 8, 227, 0.42f, selected ? softWhite : kTextDim, formatDuration(detail.pages[index].duration), 132);
        if (selected) {
            fillRect(x - 3, 205, 154, 2, kText);
            fillRect(x - 3, 244, 154, 2, kText);
            fillRect(x - 3, 205, 2, 41, kText);
            fillRect(x + 149, 205, 2, 41, kText);
        }
    }
}

// Pivot header for the tab pages: the five sections in a row, the current one bright.
void drawTilesHeader(const pspapp::App& app) {
    using namespace pspapp;
    const Locale locale = app.preferences().locale;
    static const TextId labels[] = {TextId::tile_recommend, TextId::tile_hots, TextId::tile_search,
                                    TextId::tile_discover, TextId::tile_mine};
    static const Tab tabs[] = {Tab::Recommend, Tab::Hots, Tab::Search, Tab::Discover, Tab::Mine};
    const bool pivotFocus = app.focusArea() == FocusArea::Categories;
    int x = 12;
    for (int i = 0; i < 5; ++i) {
        std::string label = text(labels[i], locale);
        for (char& c : label) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const bool active = app.tab() == tabs[i];
        drawText(x, 4, 0.9f, active ? kText : kTextDim, label, 200);
        const int width = bitmapMeasure(label, 16);
        if (active) fillRect(x, 24, width, pivotFocus ? 3 : 1, kPink);
        x += width + 16;
    }
}

// Header for the tab pages: status bar, a large lowercase title and the pivot row of sections.
void drawMetroHeader(const pspapp::App& app) {
    using namespace pspapp;
    const Locale locale = app.preferences().locale;
    static const TextId labels[] = {TextId::tile_recommend, TextId::tile_hots, TextId::tile_search,
                                    TextId::tile_discover, TextId::tile_mine};
    static const Tab tabs[] = {Tab::Recommend, Tab::Hots, Tab::Search, Tab::Discover, Tab::Mine};
    drawStatusBar();
    for (int i = 0; i < 5; ++i)
        if (app.tab() == tabs[i]) drawTitleText(10, 5, kText, lowered(text(labels[i], locale)), 440);
    const bool pivotFocus = app.focusArea() == FocusArea::Categories;
    int x = 12;
    for (int i = 0; i < 5; ++i) {
        const std::string label = lowered(text(labels[i], locale));
        const bool active = app.tab() == tabs[i];
        drawText(x, 46, 0.9f, active ? kText : kTextDim, label, 200);
        const int width = bitmapMeasure(label, 16);
        if (active) fillRect(x, 63, width, pivotFocus ? 3 : 1, kPink);
        x += width + 16;
    }
}

void drawEmpty(const std::string& title, const std::string& subtitle) {
    drawText(40, 112, 0.83f, kText, title, 400, true);
    drawText(40, 143, 0.56f, kTextDim, subtitle, 400, true);
}

void drawCardGrid(const pspapp::App& app) {
    const auto& cards = app.cards();
    const bool mat = app.preferences().shellLayout();
    if (cards.empty()) {
        if (mat) drawMaterialCard(64, 96, 394, 88, 10, false);
        if (app.tab() == pspapp::Tab::Search) {
            drawEmpty(app.query().empty() ? "搜索 Bilibili" : "没有找到相关视频",
                      app.query().empty() ? "按 " + std::string(app.preferences().confirmButton()) + " 打开系统键盘，支持中文输入"
                                          : "按 " + std::string(app.preferences().confirmButton()) + " 修改关键词");
            if (!app.searchHistory().empty()) {
                drawText(mat ? 76 : 62, 188, 0.45f, kTextDim, "最近搜索", 250);
                std::string history;
                for (size_t i = 0; i < app.searchHistory().size() && i < 4; ++i) {
                    if (!history.empty()) history += "  ·  ";
                    history += app.searchHistory()[i];
                }
                drawText(mat ? 76 : 62, 203, 0.45f, kTextDim, history, 356);
            }
        } else {
            drawEmpty("正在准备首页", BTN_TRIANGLE " 刷新 · " BTN_SELECT " 打开 PSP 网络设置");
        }
        return;
    }

    if (mat) {
        // Material Design 2 3x2 card grid next to the permanent 42px Navigation Rail:
        // 43..480 (437px) = 7px margin + 3 * 137px cards + 2 * 6px gutters + 7px margin.
        // Full-bleed top media: 137 x 77 px (137 / 77 = 1.779, exact 16:9 ratio).
        constexpr int kCols = 3;
        constexpr int kCardW = 137;
        constexpr int kCardH = 104;
        constexpr int kCovH = 77;
        constexpr int kColStride = 143;  // 6px horizontal gutter
        constexpr int kRowStride = 108;  // 4px vertical gutter
        constexpr int kStartX = 50;
        constexpr int kStartY = 32;
        constexpr int clipTop = 29;
        constexpr int clipBottom = 246;
        syncFixedWindow(app, kCols, kRowStride);
        const size_t row = app.selection() / kCols;
        const size_t totalRows = (cards.size() + kCols - 1) / kCols;
        float targetScroll = 0.0f;
        if (totalRows > 2 && row > 0) {
            const size_t topRow = std::min(row, totalRows - 2);
            targetScroll = static_cast<float>(topRow * kRowStride);
        }
        const int scroll = updateScroll(targetScroll);
        const int focused = app.focusArea() == pspapp::FocusArea::Content ? static_cast<int>(app.selection()) : -1;

        for (size_t index = 0; index < cards.size(); ++index) {
            const int x = kStartX + static_cast<int>(index % kCols) * kColStride;
            const int y = kStartY + static_cast<int>(index / kCols) * kRowStride - scroll;
            if (y >= clipBottom || y + kCardH <= clipTop) continue;
            const bool selected = static_cast<int>(index) == focused;
            const auto& card = cards[index];

            // Pure Material 2 elevation + Primary Container wash on focus (no raw border box).
            drawMaterialCardLift(x, y, kCardW, kCardH, 4, materialLift(static_cast<int>(index), focused), clipTop, clipBottom);
            drawCover(card.bvid, x, y, kCardW, kCovH, false, clipTop, clipBottom);

            // Bottom cover dark scrim: views left, duration right (mirrors wiliwili video_card.xml).
            if (y + kCovH - 14 >= clipTop && y + kCovH <= clipBottom) {
                geSprite(TexState{}, x, y + kCovH - 14, kCardW, 14, 0, 0, color(0, 0, 0, 165),
                         0, clipTop, kWidth, clipBottom);
                if (card.views > 0) {
                    drawText(x + 5, y + kCovH - 14, 0.42f, color(255, 255, 255),
                             formatCount(card.views), 78, false, clipTop, clipBottom);
                }
                if (card.duration > 0) {
                    const std::string dur = formatDuration(card.duration);
                    const int dw = bitmapMeasure(dur, 12);
                    drawText(x + kCardW - dw - 5, y + kCovH - 14, 0.42f, color(255, 255, 255), dur, dw + 4,
                             false, clipTop, clipBottom);
                }
            }

            // Clean Material 2 single-line title + optional inline reason chip + author below media.
            drawText(x + 6, y + kCovH + 2, 0.45f, selected ? kPink : kText, card.title, kCardW - 12,
                     false, clipTop, clipBottom);
            int metaX = x + 6;
            const int metaY = y + kCovH + 15;
            if (!card.rcmdReason.empty() && metaY >= clipTop && metaY + 12 <= clipBottom) {
                const int chipW = std::min(56, bitmapMeasure(card.rcmdReason, 12) + 6);
                fillRoundedClipped(metaX, metaY, chipW, 12, shellRadius(2), kMatPrimaryContainer, clipTop, clipBottom);
                drawText(metaX + 3, metaY, 0.42f, kMatOnPrimaryContainer, card.rcmdReason, chipW - 6,
                         false, clipTop, clipBottom);
                metaX += chipW + 4;
            }
            const int metaAvail = (x + kCardW - 6) - metaX;
            if (metaAvail > 16) {
                std::string meta = card.author;
                if (card.rcmdReason.empty()) {
                    const std::string age = formatRelativeAge(card.pubdate);
                    if (!age.empty()) {
                        if (!meta.empty()) meta += "  ";
                        meta += age;
                    }
                }
                drawText(metaX, metaY, 0.42f, kTextDim, meta, metaAvail, false, clipTop, clipBottom);
            }
        }
        return;
    }

    syncFixedWindow(app, 2, 162);
    const size_t row = app.selection() / 2;

    const int scroll = updateScroll(row ? static_cast<float>(row * 162 - 42) : 0.0f);

    constexpr int clipTop = 49;
    constexpr int clipBottom = 246;
    for (size_t index = 0; index < cards.size(); ++index) {
        const int x = 39 + static_cast<int>(index % 2) * 218;
        const int y = 53 + static_cast<int>(index / 2) * 162 - scroll;
        if (y >= clipBottom || y + 118 <= clipTop) continue;
        const bool selected = index == app.selection() && app.focusArea() == pspapp::FocusArea::Content;
        drawCover(cards[index].bvid, x, y, 210, 118, false, clipTop, clipBottom);
        if (selected) {
            const int markerTop = std::max(clipTop, y);
            const int markerBottom = std::min(clipBottom, y + 118);
            fillRect(x - 4, markerTop, 2, markerBottom - markerTop, kPink);
        }
        if (cards[index].duration > 0 && y + 101 >= clipTop && y + 101 < clipBottom) {
            const std::string duration = formatDuration(cards[index].duration);
            const int badgeWidth = static_cast<int>(duration.size()) * 6 + 8;
            fillRect(x + 210 - badgeWidth, y + 101, badgeWidth, 15, color(0, 0, 0));
            drawText(x + 210 - badgeWidth + 4, y + 101, 0.42f, color(255, 255, 255), duration, badgeWidth - 5,
                     false, clipTop, clipBottom);
        }
        drawText(x, y + 120, 0.7f, selected ? kPink : kText, cards[index].title, 210, false, clipTop, clipBottom);
        std::string meta = cards[index].author;
        if (cards[index].views > 0) meta += "  ·  " + formatCount(cards[index].views);
        drawText(x, y + 140, 0.51f, kTextDim, meta, 210, false, clipTop, clipBottom);
    }
}

// ---- Music mode (Now Playing) ----------------------------------------------------------------
constexpr int kLyricX = 196, kLyricWidth = 264;

float musicEase(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

float lyricSpring(float t) {
    if (t <= 0.f) return 0.f;
    if (t >= 1.f) return 1.f;
    const float x = 7.5f * t;
    return 1.f - std::exp(-x) * (std::cos(x) + std::sin(x));
}

// Interruptible 2nd-order physics spring (Apple HIG / SwiftUI-style motion).
struct MusicSpring {
    float v = 0.f, vel = 0.f, target = 0.f;
    void snap(float x) { v = target = x; vel = 0.f; }
    void step(float dt, float stiffness, float damping) {
        const float h = dt * 0.5f;
        for (int i = 0; i < 2; ++i) {
            const float a = -stiffness * (v - target) - damping * vel;
            vel += a * h;
            v += vel * h;
        }
    }
};

struct MusicColor { float r, g, b; };
struct MusicPalette { MusicColor a, b, c; };
constexpr MusicPalette kMusicFallback{{56.f, 44.f, 52.f}, {28.f, 24.f, 30.f}, {44.f, 34.f, 44.f}};

MusicColor musicColorFromSum(float r, float g, float b, float w) {
    if (w <= 0.f) return {40.f, 36.f, 42.f};
    r /= w; g /= w; b /= w;
    const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
    // Gentle saturation boost so album art washes feel vivid like Apple Music.
    constexpr float sat = 1.28f;
    r = std::clamp(luma + (r - luma) * sat, 0.f, 255.f);
    g = std::clamp(luma + (g - luma) * sat, 0.f, 255.f);
    b = std::clamp(luma + (b - luma) * sat, 0.f, 255.f);
    const float peak = std::max({r, g, b, 1.f});
    const float cap = peak > 188.f ? (188.f / peak) : (peak < 56.f ? (56.f / peak) : 1.f);
    return {r * cap, g * cap, b * cap};
}

MusicPalette musicPalette(const CoverSlot& slot) {
    const auto* pixels = reinterpret_cast<const uint16_t*>(slot.texture.data);
    float sum[3][3]{}, weights[3]{};
    for (int y = 4; y < slot.height; y += 8) {
        const int half = y >= slot.height / 2;
        for (int x = 4; x < slot.width; x += 8) {
            const unsigned p = pixels[y * slot.texWidth + x];
            const float r = (p & 31) * (255.f / 31.f);
            const float g = ((p >> 5) & 63) * (255.f / 63.f);
            const float b = ((p >> 11) & 31) * (255.f / 31.f);
            const float peak = std::max({r, g, b});
            const float chroma = peak - std::min({r, g, b});
            const float w = 1.f + chroma * (1.f / 14.f);
            sum[half][0] += r * w;
            sum[half][1] += g * w;
            sum[half][2] += b * w;
            weights[half] += w;
            // Pool 2 captures the most saturated vibrant accent across the cover.
            const float vw = 0.25f + chroma * chroma * (1.f / 1600.f);
            sum[2][0] += r * vw;
            sum[2][1] += g * vw;
            sum[2][2] += b * vw;
            weights[2] += vw;
        }
    }
    return {
        musicColorFromSum(sum[0][0], sum[0][1], sum[0][2], weights[0]),
        musicColorFromSum(sum[1][0], sum[1][1], sum[1][2], weights[1]),
        musicColorFromSum(sum[2][0], sum[2][1], sum[2][2], weights[2]),
    };
}

// Signed-distance helpers for razor-sharp, antialiased solid SF-Symbols-style music glyphs.
enum MusicGlyphId {
    MusicGlyphPlay = 0,
    MusicGlyphPause,
    MusicGlyphPrev,
    MusicGlyphNext,
    MusicGlyphNote,
    MusicGlyphGlow,
    MusicGlyphShadow,
    MusicGlyphCount
};

float sdRoundedBox(float px, float py, float bx, float by, float r) {
    const float qx = std::fabs(px) - bx + r;
    const float qy = std::fabs(py) - by + r;
    const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - r;
}

float sdTriangle(float px, float py, float x0, float y0, float x1, float y1, float x2, float y2) {
    const float e0x = x1 - x0, e0y = y1 - y0;
    const float e1x = x2 - x1, e1y = y2 - y1;
    const float e2x = x0 - x2, e2y = y0 - y2;
    const float v0x = px - x0, v0y = py - y0;
    const float v1x = px - x1, v1y = py - y1;
    const float v2x = px - x2, v2y = py - y2;
    const auto proj = [](float vx, float vy, float ex, float ey) {
        const float t = std::clamp((vx * ex + vy * ey) / (ex * ex + ey * ey), 0.f, 1.f);
        const float dx = vx - ex * t, dy = vy - ey * t;
        return dx * dx + dy * dy;
    };
    const float d2 = std::min({proj(v0x, v0y, e0x, e0y), proj(v1x, v1y, e1x, e1y), proj(v2x, v2y, e2x, e2y)});
    const float s = (e0x * e2y - e0y * e2x) >= 0.f ? 1.f : -1.f;
    const float inside = std::min({s * (v0x * e0y - v0y * e0x),
                                   s * (v1x * e1y - v1y * e1x),
                                   s * (v2x * e2y - v2y * e2x)});
    return (inside > 0.f ? -1.f : 1.f) * std::sqrt(d2);
}

float sdSegment(float px, float py, float x1, float y1, float x2, float y2) {
    const float dx = x2 - x1, dy = y2 - y1;
    const float t = std::clamp(((px - x1) * dx + (py - y1) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    const float cx = x1 + dx * t - px, cy = y1 + dy * t - py;
    return std::sqrt(cx * cx + cy * cy);
}

const SpriteRef* musicGlyphSprite(MusicGlyphId id) {
    constexpr int kTex = 40;
    const uint32_t key = (5u << 28) | (static_cast<uint32_t>(id) << 8) | kTex;
    if (const SpriteRef* ref = maskSprite(key)) return ref;
    std::vector<uint8_t> bmp(kTex * kTex, 0);
    const float scale = 32.f / kTex;
    for (int py = 0; py < kTex; ++py) for (int px = 0; px < kTex; ++px) {
        const float gx = (px + 0.5f) * scale;
        const float gy = (py + 0.5f) * scale;
        float alpha = 0.f;
        if (id == MusicGlyphGlow) {
            const float dx = (gx - 16.f) / 15.f, dy = (gy - 16.f) / 15.f;
            const float r = std::sqrt(dx * dx + dy * dy);
            alpha = 1.f - musicEase(r);
        } else if (id == MusicGlyphShadow) {
            // Continuous Gaussian falloff around a rounded square for true soft cover shadow.
            const float d = std::max(0.f, sdRoundedBox(gx - 16.f, gy - 16.f, 10.2f, 10.2f, 2.0f));
            const float t = d / 5.4f;
            alpha = t >= 1.f ? 0.f : std::exp(-3.2f * t * t) * (1.f - t * t);
        } else {
            float d = 1e9f;
            switch (id) {
                case MusicGlyphPlay:
                    // Optically centered solid rounded triangle (SF play.fill).
                    d = sdTriangle(gx, gy, 9.5f, 6.2f, 25.5f, 16.0f, 9.5f, 25.8f) - 1.6f;
                    break;
                case MusicGlyphPause:
                    // Two solid rounded vertical bars (SF pause.fill).
                    d = std::min(sdRoundedBox(gx - 10.6f, gy - 16.f, 3.3f, 10.2f, 1.6f),
                                 sdRoundedBox(gx - 21.4f, gy - 16.f, 3.3f, 10.2f, 1.6f));
                    break;
                case MusicGlyphNext:
                    // Double solid overlapping rounded triangles (SF forward.fill).
                    d = std::min(sdTriangle(gx, gy, 5.2f, 8.6f, 16.8f, 16.0f, 5.2f, 23.4f) - 1.2f,
                                 sdTriangle(gx, gy, 15.8f, 8.6f, 27.4f, 16.0f, 15.8f, 23.4f) - 1.2f);
                    break;
                case MusicGlyphPrev:
                    // Mirror of Next (SF backward.fill).
                    d = std::min(sdTriangle(gx, gy, 26.8f, 8.6f, 15.2f, 16.0f, 26.8f, 23.4f) - 1.2f,
                                 sdTriangle(gx, gy, 16.2f, 8.6f, 4.6f, 16.0f, 16.2f, 23.4f) - 1.2f);
                    break;
                case MusicGlyphNote: {
                    // Solid eighth-note pair for frosted fallback cover.
                    const float stemL = sdSegment(gx, gy, 11.5f, 23.0f, 11.5f, 8.2f) - 1.3f;
                    const float stemR = sdSegment(gx, gy, 23.5f, 20.5f, 23.5f, 6.2f) - 1.3f;
                    const float beam = std::min(
                        sdTriangle(gx, gy, 10.5f, 7.6f, 24.5f, 5.2f, 24.5f, 9.6f),
                        sdTriangle(gx, gy, 10.5f, 7.6f, 24.5f, 9.6f, 10.5f, 12.0f)) - 0.5f;
                    const auto head = [&](float cx, float cy) {
                        const float dx = (gx - cx) * 0.92f + (gy - cy) * 0.30f;
                        const float dy = -(gx - cx) * 0.30f + (gy - cy) * 0.92f;
                        return std::sqrt((dx / 3.8f) * (dx / 3.8f) + (dy / 2.8f) * (dy / 2.8f)) * 3.2f - 3.2f;
                    };
                    d = std::min({stemL, stemR, beam, head(8.8f, 23.2f), head(20.8f, 20.7f)});
                    break;
                }
                default: break;
            }
            alpha = std::clamp(0.5f - d / scale, 0.f, 1.f);
        }
        bmp[static_cast<size_t>(py) * kTex + px] = static_cast<uint8_t>(255.f * alpha + 0.5f);
    }
    return addMaskSprite(key, kTex, kTex, bmp.data());
}

void drawMusicGlyph(MusicGlyphId id, int cx, int cy, float size, uint32_t shade) {
    if ((shade >> 24) == 0) return;
    const SpriteRef* ref = musicGlyphSprite(id);
    if (!ref) return;
    const int s = std::max(1, static_cast<int>(size + 0.5f));
    drawMaskScaled(*ref, cx - s / 2, cy - s / 2, s, s, shade);
}

struct MusicMotion {
    uint64_t page = 0;
    unsigned coverTicket = 0;
    int64_t lastFrame = 0;
    int64_t lastPosMs = -1;
    size_t lastIndex = 0;
    bool lastPaused = false;
    bool initialized = false;

    float phaseA = 0.f, phaseB = 0.f, phaseC = 0.f;
    float meshSpeed = 1.f;
    MusicPalette cur = kMusicFallback;
    MusicPalette target = kMusicFallback;

    MusicSpring coverScale;
    MusicSpring coverX, coverY, coverSize;
    MusicSpring lyricsMix, queueMix;
    MusicSpring playScale, prevScale, nextScale;
    MusicSpring barHeight;
    float playFlash = 0.f, prevFlash = 0.f, nextFlash = 0.f;
    float seekTimer = 0.f;
};

MusicMotion& updateMusicMotion(uint64_t page, const pspapp::MusicView& view, pspapp::MusicPanel panel,
                               const CoverSlot* cover, bool coversEnabled, bool playing, int64_t now) {
    static MusicMotion m;
    const bool lyrics = panel == pspapp::MusicPanel::Lyrics;
    const bool queue = panel == pspapp::MusicPanel::Queue;

    if (!m.initialized || page != m.page) {
        m.initialized = true;
        m.page = page;
        m.coverTicket = 0;
        m.lastFrame = now;
        m.lastPosMs = view.positionMs;
        m.lastIndex = view.index;
        m.lastPaused = view.paused;
        m.phaseA = m.phaseB = m.phaseC = 0.f;
        m.meshSpeed = playing ? 1.f : 0.08f;
        m.cur = m.target = kMusicFallback;
        m.coverScale.snap(playing ? 1.f : 0.90f);
        m.coverX.snap(28.f);
        m.coverY.snap(lyrics ? 16.f : 40.f);
        m.coverSize.snap(lyrics ? 144.f : 176.f);
        m.lyricsMix.snap(lyrics ? 1.f : 0.f);
        m.queueMix.snap(queue ? 1.f : 0.f);
        m.playScale.snap(1.f);
        m.prevScale.snap(1.f);
        m.nextScale.snap(1.f);
        m.barHeight.snap(4.5f);
        m.playFlash = m.prevFlash = m.nextFlash = m.seekTimer = 0.f;
    }

    const float dt = std::clamp((now - m.lastFrame) * 0.001f, 0.001f, 0.04f);
    m.lastFrame = now;

    // Detect state transitions for tactile spring impulses.
    if (view.paused != m.lastPaused) {
        m.lastPaused = view.paused;
        m.playScale.v = 0.80f;
        m.playScale.vel = 2.0f;
        m.playFlash = 1.f;
    }
    if (view.index != m.lastIndex) {
        if (view.index > m.lastIndex) {
            m.nextScale.v = 0.80f;
            m.nextScale.vel = 2.1f;
            m.nextFlash = 1.f;
        } else {
            m.prevScale.v = 0.80f;
            m.prevScale.vel = 2.1f;
            m.prevFlash = 1.f;
        }
        m.coverScale.vel -= 0.55f;
        m.lastIndex = view.index;
        m.lastPosMs = view.positionMs;
    } else if (m.lastPosMs >= 0 && std::llabs(view.positionMs - m.lastPosMs) > 1600) {
        m.seekTimer = 0.45f;
    }
    m.lastPosMs = view.positionMs;

    if ((cover && cover->ticket != m.coverTicket) || (!coversEnabled && m.coverTicket != 0)) {
        m.target = cover ? musicPalette(*cover) : kMusicFallback;
        m.coverTicket = cover ? cover->ticket : 0;
    }

    // Smooth exponential color morph (~1.2s velvety tail).
    const float ck = 1.f - std::exp(-dt * 3.0f);
    const auto blendC = [&](MusicColor& dst, const MusicColor& src) {
        dst.r += (src.r - dst.r) * ck;
        dst.g += (src.g - dst.g) * ck;
        dst.b += (src.b - dst.b) * ck;
    };
    blendC(m.cur.a, m.target.a);
    blendC(m.cur.b, m.target.b);
    blendC(m.cur.c, m.target.c);

    // Smooth mesh velocity inertia; 3 independent phases wrap cleanly at 2*pi with zero jump.
    const float targetSpeed = playing ? 1.f : 0.08f;
    m.meshSpeed += (targetSpeed - m.meshSpeed) * (1.f - std::exp(-dt * 4.5f));
    constexpr float kTwoPi = 6.2831853f;
    const auto advancePhase = [&](float& ph, float rate) {
        ph += dt * rate * m.meshSpeed;
        if (ph >= kTwoPi) ph -= kTwoPi;
    };
    advancePhase(m.phaseA, 0.56f);
    advancePhase(m.phaseB, 0.41f);
    advancePhase(m.phaseC, 0.29f);

    // Cover breathing spring: underdamped on Play, calm critically-damped on Pause.
    m.coverScale.target = playing ? 1.f : 0.90f;
    if (playing) m.coverScale.step(dt, 210.f, 21.f);
    else         m.coverScale.step(dt, 240.f, 29.f);

    // Hero cover morph across Main / Queue / Lyrics panels.
    m.coverX.target = 28.f;
    m.coverY.target = lyrics ? 16.f : 40.f;
    m.coverSize.target = lyrics ? 144.f : 176.f;
    m.coverX.step(dt, 220.f, 28.f);
    m.coverY.step(dt, 220.f, 28.f);
    m.coverSize.step(dt, 220.f, 28.f);

    m.lyricsMix.target = lyrics ? 1.f : 0.f;
    m.queueMix.target = queue ? 1.f : 0.f;
    m.lyricsMix.step(dt, 240.f, 30.f);
    m.queueMix.step(dt, 240.f, 30.f);

    // Tactile icon springs & halo flashes.
    m.playScale.target = 1.f;
    m.prevScale.target = 1.f;
    m.nextScale.target = 1.f;
    m.playScale.step(dt, 420.f, 26.f);
    m.prevScale.step(dt, 420.f, 26.f);
    m.nextScale.step(dt, 420.f, 26.f);
    const float flashDecay = std::exp(-dt * 9.f);
    m.playFlash *= flashDecay;
    m.prevFlash *= flashDecay;
    m.nextFlash *= flashDecay;

    // Scrubber seek bloom.
    if (m.seekTimer > 0.f) m.seekTimer = std::max(0.f, m.seekTimer - dt);
    m.barHeight.target = m.seekTimer > 0.f ? 7.5f : 4.5f;
    m.barHeight.step(dt, 320.f, 32.f);

    return m;
}

void drawMusicBackground(const MusicMotion& m) {
    // A 3-pool Gouraud mesh lets the GE interpolate moving pools of colour in one draw.
    constexpr int columns = 6, rows = 4, count = columns * rows * 6;
    Vtx grid[rows + 1][columns + 1];
    const float ax = 0.30f + 0.24f * std::sin(m.phaseA), ay = 0.30f + 0.18f * std::cos(m.phaseA);
    const float bx = 0.72f + 0.22f * std::cos(m.phaseB), by = 0.70f + 0.18f * std::sin(m.phaseB + 0.8f);
    const float cx = 0.52f + 0.20f * std::sin(m.phaseC + 2.1f), cy = 0.22f + 0.14f * std::cos(m.phaseC + 1.0f);
    for (int y = 0; y <= rows; ++y) for (int x = 0; x <= columns; ++x) {
        const float u = x / static_cast<float>(columns), v = y / static_cast<float>(rows);
        const float wa = 1.f / (1.f + 12.f * (u - ax) * (u - ax) + 7.f * (v - ay) * (v - ay));
        const float wb = 1.f / (1.f + 10.f * (u - bx) * (u - bx) + 8.f * (v - by) * (v - by));
        const float wc = 0.75f / (1.f + 14.f * (u - cx) * (u - cx) + 10.f * (v - cy) * (v - cy));
        const float wsum = wa + wb + wc;
        const float mixR = (m.cur.a.r * wa + m.cur.b.r * wb + m.cur.c.r * wc) / wsum;
        const float mixG = (m.cur.a.g * wa + m.cur.b.g * wb + m.cur.c.g * wc) / wsum;
        const float mixB = (m.cur.a.b * wa + m.cur.b.b * wb + m.cur.c.b * wc) / wsum;
        // Soft legibility scrim: slightly deeper toward bottom-right where controls sit.
        const float scrim = (0.86f - 0.18f * u) * (0.90f - 0.22f * v);
        const float energy = std::min(1.f, (wa + wb + wc) * 0.62f) * scrim;
        const auto r = static_cast<uint8_t>(std::clamp(14.f + (mixR - 14.f) * energy, 0.f, 255.f));
        const auto g = static_cast<uint8_t>(std::clamp(13.f + (mixG - 13.f) * energy, 0.f, 255.f));
        const auto b = static_cast<uint8_t>(std::clamp(16.f + (mixB - 16.f) * energy, 0.f, 255.f));
        grid[y][x] = {0, 0, color(r, g, b), static_cast<int16_t>(x * kWidth / columns),
                      static_cast<int16_t>(y * kHeight / rows), 0, 0};
    }
    geEmit();
    constexpr size_t bytes = count * sizeof(Vtx);
    if (listUsed + bytes + 512 > kListBudget) geRestartRaw();
    geApplyTexture(TexState{});
    auto* vertices = static_cast<Vtx*>(sceGuGetMemory(bytes));
    for (int y = 0; y < rows; ++y) for (int x = 0; x < columns; ++x) {
        *vertices++ = grid[y][x];
        *vertices++ = grid[y + 1][x];
        *vertices++ = grid[y][x + 1];
        *vertices++ = grid[y][x + 1];
        *vertices++ = grid[y + 1][x];
        *vertices++ = grid[y + 1][x + 1];
    }
    sceGuShadeModel(GU_SMOOTH);
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   count, nullptr, vertices - count);
    sceGuShadeModel(GU_FLAT);
    listUsed += bytes + 512;
#ifdef BILI_UI_FRAME_STATS
    ++statBatches;
#endif
}

void drawMusicBar(int x, int y, int w, int64_t position, int64_t duration, float heightPx, bool seeking, uint8_t alpha) {
    if (alpha < 4) return;
    const int h = std::max(3, static_cast<int>(heightPx + 0.5f));
    const int r = h / 2;
    const int top = y - h / 2;
    const auto trackA = static_cast<uint8_t>(56 * alpha / 255);
    const auto fillA = static_cast<uint8_t>((seeking ? 255 : 224) * alpha / 255);
    fillRounded(x, top, w, h, r, color(255, 255, 255, trackA));
    const int filled = duration > 0 ? static_cast<int>(w * std::clamp<int64_t>(position, 0, duration) / duration) : 0;
    if (filled > 0) fillRounded(x, top, std::max(filled, h), h, r, color(255, 255, 255, fillA));
}

int drawMusicPill(int x, int y, const std::string& label, bool active, uint8_t alpha) {
    const int w = bitmapMeasure(label, 12) + 18;
    if (alpha < 4) return w;
    const auto bgA = static_cast<uint8_t>((active ? 56 : 26) * alpha / 255);
    const auto fgA = static_cast<uint8_t>((active ? 255 : 185) * alpha / 255);
    fillRounded(x, y, w, 20, 10, color(255, 255, 255, bgA));
    drawText(x + 9, y + 4, 0.5f, color(255, 255, 255, fgA), label, w - 12);
    return w;
}

void drawMusicChip(int right, int y, const std::string& label, bool active = false, uint8_t alpha = 255) {
    const int w = bitmapMeasure(label, 12) + 18;
    drawMusicPill(right - w, y, label, active, alpha);
}

std::string musicRepeatText(const pspapp::App& app, pspapp::RepeatMode mode) {
    return uiText(app, mode == pspapp::RepeatMode::All ? pspapp::TextId::music_repeat_all
                       : mode == pspapp::RepeatMode::One ? pspapp::TextId::music_repeat_one
                                                         : pspapp::TextId::music_repeat_once);
}

void drawMusicCover(const CoverSlot* slot, float fx, float fy, float fsize, float lift) {
    const int size = std::max(32, static_cast<int>(fsize + 0.5f));
    const int x = static_cast<int>(fx + 0.5f);
    const int y = static_cast<int>(fy + 0.5f);
    // Single hardware-filtered Gaussian ambient drop shadow (zero stepped boxes).
    const float k = std::clamp(lift, 0.f, 1.f);
    const float shadowScale = 1.24f + 0.08f * k;
    const int dropY = static_cast<int>(4.f + 5.f * k + 0.5f);
    drawMusicGlyph(MusicGlyphShadow, x + size / 2, y + size / 2 + dropY, size * shadowScale,
                   color(0, 0, 0, static_cast<uint8_t>(92 + 54 * k)));

    if (slot) {
        // Draw the 8px rounded silhouette in strips so the flowing background shows at the corners.
        constexpr int insets[] = {7, 5, 3, 2, 1, 1};
        constexpr int radius = sizeof(insets) / sizeof(insets[0]);
        const int side = std::min(slot->width, slot->height);
        const TexState tex{TexKind::Color5650, slot->texture.data, slot->texWidth, slot->texHeight, true};
        const auto strip = [&](int top, int bottom, int inset) {
            geSprite(tex, x, y, size, size, (slot->width - side) / 2, (slot->height - side) / 2,
                     side, side, kMusicText, x + inset, top, x + size - inset, bottom);
        };
        strip(y + radius, y + size - radius, 0);
        for (int i = 0; i < radius; ++i) {
            strip(y + i, y + i + 1, insets[i]);
            strip(y + size - i - 1, y + size - i, insets[i]);
        }
    } else {
        // Frosted-glass fallback card with subtle translucent hairline border and solid note glyph.
        fillRounded(x, y, size, size, 8, color(255, 255, 255, 22));
        geSprite(TexState{}, x + 8, y, size - 16, 1, 0, 0, color(255, 255, 255, 40));
        geSprite(TexState{}, x + 8, y + size - 1, size - 16, 1, 0, 0, color(255, 255, 255, 24));
        geSprite(TexState{}, x, y + 8, 1, size - 16, 0, 0, color(255, 255, 255, 30));
        geSprite(TexState{}, x + size - 1, y + 8, 1, size - 16, 0, 0, color(255, 255, 255, 30));
        drawMusicGlyph(MusicGlyphNote, x + size / 2, y + size / 2, size * 0.34f, color(255, 255, 255, 118));
    }
}

bool timedLyricCharacter(uint32_t cp) {
    return cp > ' ' && cp != 0x00a0 && cp != 0x3000;
}

void drawLyricCue(std::string_view text, int centerY, float scale, float focus, float edge,
                  int64_t elapsedMs, int64_t durationMs, int top, int bottom) {
    constexpr int maxLines = 3;
    constexpr int wrapWidth = kLyricWidth * 100 / 108;
    constexpr float fallbackScale = kLyricFontSize / 16.f;
    std::string_view lines[maxLines];
    int count = 0, width = 0, characters = 0;
    size_t start = 0, pos = 0;
    // Wrap at the largest size. The text keeps its line breaks through the zoom.
    while (pos < text.size()) {
        const size_t offset = pos;
        const uint32_t cp = bitmapNext(text, pos);
        if (timedLyricCharacter(cp)) ++characters;
        if (count == maxLines) continue;
        int advance = lyricAdvance(cp);
        if (!advance) advance = static_cast<int>(bitmapAdvance(cp, 16) * fallbackScale);
        if (cp == '\n' || width + advance > wrapWidth) {
            lines[count++] = text.substr(start, offset - start);
            start = cp == '\n' ? pos : offset;
            width = 0;
        }
        if (cp != '\n') width += advance;
    }
    if (count < maxLines && start < pos) lines[count++] = text.substr(start, pos - start);

    const float characterMs = static_cast<float>(std::max<int64_t>(1, durationMs)) / std::max(1, characters);
    const float head = elapsedMs / characterMs;
    const int lineHeight = static_cast<int>(29.f * scale + 0.5f);
    const int firstY = centerY - count * lineHeight / 2;
    const auto alpha = static_cast<uint8_t>(255.f * edge * (0.34f + 0.22f * focus));
    const uint32_t base = color(255, 255, 255, alpha);
    const uint32_t lit = color(255, 255, 255, static_cast<uint8_t>(255.f * focus * edge));
    int character = 0;
    for (int i = 0; i < count; ++i) {
        const int y = firstY + i * lineHeight;
        int offset = 0;
        for (size_t p = 0; p < lines[i].size();) {
            const uint32_t cp = bitmapNext(lines[i], p);
            const float fill = timedLyricCharacter(cp) ? head - character++ : 0.f;
            if (y + lineHeight <= top - 2 || y >= bottom + 4) continue;
            const auto* heavy = lyricAdvance(cp) ? lyricCell(cp) : nullptr;
            const auto* glyph = heavy ? heavy : bodyCell(cp, 16);
            if (!glyph) continue;
            const float glyphScale = heavy ? scale : scale * fallbackScale;
            const float stroke = std::clamp(fill, 0.f, 1.f);
            const float emphasis = 0.18f * stroke * (1.f - stroke) * focus;
            const float lift = 3.f * focus * musicEase(fill * characterMs / std::max(650.f, characterMs));
            const int gx = kLyricX + static_cast<int>(offset * scale - glyph->width * glyphScale * emphasis / 2.f + 0.5f);
            const int gy = y - static_cast<int>(lift + glyph->height * glyphScale * emphasis + 0.5f);
            const int w = static_cast<int>(glyph->width * glyphScale * (1.f + emphasis) + 0.5f);
            const int h = static_cast<int>(glyph->height * glyphScale * (1.f + emphasis) + 0.5f);
            const int right = kLyricX + kLyricWidth;
            const TexState tex = heavy ? titleAtlas.tex(true) : bodyAtlas.tex(true);
            const auto draw = [&](uint32_t shade, int left, int end) {
                geSprite(tex, gx, gy, w, h, glyph->u, glyph->v, glyph->width, glyph->height,
                         shade, left, top, end, bottom);
            };
            if (fill >= 1.f && focus >= 1.f) {
                draw(lit, kLyricX, right);
            } else {
                draw(base, kLyricX, right);
                if (fill > 0.f && focus > 0.f) {
                    // Only the leading character needs a soft edge. Completed glyphs are one draw.
                    const int cutoff = static_cast<int>(w * stroke + 0.5f);
                    const int soft = fill >= 1.f ? 0 : std::min(3, cutoff);
                    draw(lit, gx, std::min(right, gx + cutoff - soft));
                    for (int j = 0; j < soft; ++j) {
                        const int x = gx + cutoff - soft + j;
                        const unsigned opacity = (lit >> 24) * (soft - j) / (soft + 1);
                        draw((lit & 0xffffffu) | (opacity << 24), x, std::min(right, x + 1));
                    }
                }
            }
            offset += heavy ? glyph->advance : static_cast<int>(glyph->advance * fallbackScale);
        }
    }
}

void drawMusicLyrics(const pspapp::App& app, const pspapp::MusicView& view, int64_t now, float mix) {
    if (mix < 0.02f) return;
    const auto a = static_cast<uint8_t>(std::clamp(mix, 0.f, 1.f) * 255.f);
    constexpr int top = 43, bottom = 247, centerY = 129, pitch = 70;
    if (!view.lyrics || view.lyrics->empty()) {
        drawText(kLyricX, 118, 0.7f, color(255, 255, 255, static_cast<uint8_t>(160 * a / 255)),
                 uiText(app, pspapp::TextId::music_no_lyrics), kLyricWidth, true);
        return;
    }
    const size_t track = std::min(view.lyricTrack, view.lyrics->size() - 1);
    const auto& list = (*view.lyrics)[track];
    const auto& cues = list.cues;
    drawText(kLyricX, 22, 0.5f, color(255, 255, 255, static_cast<uint8_t>(160 * a / 255)),
             "CC · " + list.label + (view.lyrics->size() > 1
                 ? " (" + std::to_string(track + 1) + "/" + std::to_string(view.lyrics->size()) + ")" : ""), 131);

    const int current = pspapp::lyricIndexAt(cues, view.positionMs);
    const int focus = std::max(current, 0);
    static std::weak_ptr<const std::vector<pspapp::SubtitleTrack>> lastLyrics;
    static size_t lastTrack = 0;
    static uint64_t lastPage = 0;
    static int previous = -1, active = -1;
    static int64_t change = 0, lastFrame = 0, lastPosition = 0;
    const bool snap = lastPage != app.pageKey() || lastLyrics.lock() != view.lyrics || lastTrack != track ||
                      now - lastFrame > 250 || view.positionMs < lastPosition ||
                      view.positionMs - lastPosition > 750 || std::abs(current - active) > 1;
    if (snap || current != active) {
        previous = snap ? current : active;
        active = current;
        change = now;
        lastPage = app.pageKey();
        lastLyrics = view.lyrics;
        lastTrack = track;
    }
    lastFrame = now;
    lastPosition = view.positionMs;
    const int previousFocus = std::max(previous, 0);
    const int first = std::max(0, std::min(previousFocus, focus) - 2);
    const int last = std::min(static_cast<int>(cues.size()) - 1, std::max(previousFocus, focus) + 2);
    const float settleMs = current >= 0 && current + 1 < static_cast<int>(cues.size())
        ? static_cast<float>(std::clamp<int64_t>(cues[current + 1].startMs - cues[current].startMs - 130, 100, 520))
        : 520.f;
    for (int i = first; i <= last; ++i) {
        const float delay = std::clamp(i - previousFocus + 1, 0, 3) * (settleMs / 12.f);
        const float slide = lyricSpring((now - change - delay) / settleMs);
        const float highlight = musicEase((now - change) / 230.f);
        const float glow = (i == previous ? 1.f - highlight : 0.f) + (i == current ? highlight : 0.f);
        const float scroll = previousFocus + (focus - previousFocus) * slide;
        const int y = centerY + static_cast<int>((i - scroll) * pitch);
        const float edge = musicEase((y - top + 12) / 32.f) * musicEase((bottom - y + 12) / 32.f) * mix;
        if (edge <= 0.f) continue;
        const auto& cue = cues[i];
        drawLyricCue(cue.text, y, 0.86f + 0.22f * glow, glow, edge,
                     view.positionMs - cue.startMs, cue.endMs - cue.startMs, top, bottom);
    }
}

void drawMusicQueue(const pspapp::App& app, const pspapp::MusicView& view, float mix) {
    if (mix < 0.02f) return;
    const auto alpha = static_cast<uint8_t>(std::clamp(mix, 0.f, 1.f) * 255.f);
    const int yOff = static_cast<int>((1.f - std::clamp(mix, 0.f, 1.f)) * 10.f + 0.5f);
    constexpr int rx = 228, rw = 224, top = 44, pitch = 34, rows = 5;
    drawText(rx, 14 + yOff, 0.9f, color(255, 255, 255, alpha), uiText(app, pspapp::TextId::music_queue_title), 120);
    drawMusicChip(rx + rw, 14 + yOff, BTN_TRIANGLE " " + musicRepeatText(app, view.repeat),
                  view.repeat != pspapp::RepeatMode::Once, alpha);
    const auto& tracks = app.musicTracks();
    const size_t focus = std::min(app.musicQueueFocus(), tracks.empty() ? size_t{0} : tracks.size() - 1);
    const size_t first = tracks.size() <= static_cast<size_t>(rows) ? 0
        : std::min(focus >= 2 ? focus - 2 : 0, tracks.size() - rows);
    for (size_t row = 0; row < static_cast<size_t>(rows) && first + row < tracks.size(); ++row) {
        const size_t index = first + row;
        const int y = top + yOff + static_cast<int>(row) * pitch;
        const bool playing = index == view.index;
        if (index == focus)
            fillRounded(rx - 4, y, rw + 8, 28, 7, color(255, 255, 255, static_cast<uint8_t>(44 * alpha / 255)));
        const uint32_t shade = color(255, 255, 255, static_cast<uint8_t>((playing ? 255 : 205) * alpha / 255));
        const uint32_t dim = color(255, 255, 255, static_cast<uint8_t>(145 * alpha / 255));
        if (playing) {
            fillRect(rx + 3, y + 14, 3, 7, shade);
            fillRect(rx + 8, y + 8, 3, 13, shade);
            fillRect(rx + 13, y + 11, 3, 10, shade);
        } else {
            drawText(rx + 3, y + 7, 0.5f, dim, std::to_string(index + 1), 20);
        }
        const std::string duration = formatDuration(tracks[index].durationSec);
        const int durationWidth = bitmapMeasure(duration, 12);
        drawText(rx + rw - durationWidth, y + 8, 0.5f, dim, duration, durationWidth + 4);
        drawText(rx + 26, y + 6, 0.7f, shade, "P" + std::to_string(index + 1) + "  " + tracks[index].title,
                 rw - 34 - durationWidth);
    }
}

std::string musicStatus(const pspapp::App& app, const pspapp::MusicView& view) {
    std::string status;
    switch (view.state) {
        case pspapp::MusicState::Opening: status = uiText(app, pspapp::TextId::music_loading); break;
        case pspapp::MusicState::Buffering: status = uiText(app, pspapp::TextId::music_buffering); break;
        case pspapp::MusicState::Ended:
            status = uiText(app, pspapp::TextId::music_ended, {{"confirm", app.preferences().confirmButton()}}); break;
        case pspapp::MusicState::Failed:
            status = uiText(app, pspapp::TextId::music_failed, {{"confirm", app.preferences().confirmButton()}}); break;
        default: break;
    }
    return status;
}

void drawMusicProgress(int x, int y, int w, const pspapp::MusicView& view, float barH, bool seeking, uint8_t alpha) {
    if (alpha < 4) return;
    drawMusicBar(x, y, w, view.positionMs, view.durationMs, barH, seeking, alpha);
    const uint32_t dim = color(255, 255, 255, static_cast<uint8_t>(145 * alpha / 255));
    drawText(x, y + 9, 0.5f, dim, formatDuration(static_cast<int>(view.positionMs / 1000)), 60);
    const std::string remaining = "-" + formatDuration(static_cast<int>(
        std::max<int64_t>(0, view.durationMs - view.positionMs) / 1000));
    drawText(x + w - bitmapMeasure(remaining, 12), y + 9, 0.5f, dim, remaining, 70);
}

void drawMusicTransportCluster(int cx, int cy, int gap, float playSize, float skipSize,
                               const pspapp::MusicView& view, const MusicMotion& m, uint8_t alpha) {
    if (alpha < 4) return;
    const bool showPlay = view.paused || view.state == pspapp::MusicState::Ended ||
                          view.state == pspapp::MusicState::Failed;
    const uint32_t primary = color(255, 255, 255, alpha);
    const uint32_t skipCol = color(255, 255, 255, static_cast<uint8_t>(235 * alpha / 255));
    if (m.prevFlash > 0.02f)
        drawMusicGlyph(MusicGlyphGlow, cx - gap, cy, skipSize * 1.9f,
                       color(255, 255, 255, static_cast<uint8_t>(64 * m.prevFlash * alpha / 255)));
    if (m.playFlash > 0.02f)
        drawMusicGlyph(MusicGlyphGlow, cx, cy, playSize * 1.8f,
                       color(255, 255, 255, static_cast<uint8_t>(68 * m.playFlash * alpha / 255)));
    if (m.nextFlash > 0.02f)
        drawMusicGlyph(MusicGlyphGlow, cx + gap, cy, skipSize * 1.9f,
                       color(255, 255, 255, static_cast<uint8_t>(64 * m.nextFlash * alpha / 255)));
    drawMusicGlyph(MusicGlyphPrev, cx - gap, cy, skipSize * m.prevScale.v, skipCol);
    drawMusicGlyph(showPlay ? MusicGlyphPlay : MusicGlyphPause, cx, cy, playSize * m.playScale.v, primary);
    drawMusicGlyph(MusicGlyphNext, cx + gap, cy, skipSize * m.nextScale.v, skipCol);
}

void drawMusicControls(const pspapp::App& app, const pspapp::MusicView& view, const MusicMotion& m,
                       const std::string& title, const std::string& sub, size_t index, size_t total, float mix) {
    if (mix < 0.02f) return;
    const auto alpha = static_cast<uint8_t>(std::clamp(mix, 0.f, 1.f) * 255.f);
    const int yOff = static_cast<int>((1.f - std::clamp(mix, 0.f, 1.f)) * 10.f + 0.5f);
    constexpr int rx = 228, rw = 224;

    if (total > 1) {
        drawText(rx, 20 + yOff, 0.5f, color(255, 255, 255, static_cast<uint8_t>(138 * alpha / 255)),
                 std::to_string(index + 1) + " / " + std::to_string(total), 80);
    }
    drawWrapped(rx, 46 + yOff, 0.9f, color(255, 255, 255, alpha), title, rw, 2, 20);
    const std::string status = musicStatus(app, view);
    const uint32_t subCol = status.empty()
        ? color(255, 255, 255, static_cast<uint8_t>(172 * alpha / 255))
        : color(255, 200, 214, static_cast<uint8_t>(238 * alpha / 255));
    drawText(rx, 92 + yOff, 0.5f, subCol, status.empty() ? sub : status, rw);
    drawMusicProgress(rx, 130 + yOff, rw, view, m.barHeight.v, m.seekTimer > 0.f, alpha);

    // Primary Apple Music solid transport cluster: Prev, Play/Pause, Next.
    constexpr int centerY = 178, gap = 54;
    const int tc = rx + rw / 2;
    drawMusicTransportCluster(tc, centerY + yOff, gap, 30.f, 22.f, view, m, alpha);
    const uint32_t keyCol = color(255, 255, 255, static_cast<uint8_t>(118 * alpha / 255));
    drawText(tc - gap - 14, centerY + 19 + yOff, 0.46f, keyCol, BTN_L, 28, true);
    drawText(tc - 14, centerY + 19 + yOff, 0.46f, keyCol, app.preferences().confirmButton(), 28, true);
    drawText(tc + gap - 14, centerY + 19 + yOff, 0.46f, keyCol, BTN_R, 28, true);

    // Subtle Apple Music icon-only secondary row (no bulky text pills):
    // repeat state on the left (highlighted soft glass circle only when active), queue on the right if multi-track.
    const int secY = 224 + yOff;
    const bool repeatOn = view.repeat != pspapp::RepeatMode::Once;
    const int repeatIcon = view.repeat == pspapp::RepeatMode::All ? IconRepeat
                         : view.repeat == pspapp::RepeatMode::One ? IconRepeatOne : IconOnce;
    const int secGap = total > 1 ? 36 : 0;
    const int repX = tc - secGap;
    if (repeatOn) {
        fillRounded(repX - 13, secY - 12, 26, 24, 12, color(255, 255, 255, static_cast<uint8_t>(44 * alpha / 255)));
    }
    const auto repAlpha = static_cast<uint8_t>((repeatOn ? 255 : 128) * alpha / 255);
    const SpriteRef* repRef = maskSprite((2u << 28) | (static_cast<uint32_t>(repeatIcon) << 8) | 22u);
    if (!repRef) {
        const auto& bmp = iconBitmap(repeatIcon, 22);
        if (!bmp.empty()) repRef = addMaskSprite((2u << 28) | (static_cast<uint32_t>(repeatIcon) << 8) | 22u, 22, 22, bmp.data());
    }
    if (repRef) drawMaskScaled(*repRef, repX - 9, secY - 9, 18, 18, color(255, 255, 255, repAlpha));
    if (total > 1) {
        const int qX = tc + secGap;
        const SpriteRef* qRef = maskSprite((2u << 28) | (static_cast<uint32_t>(IconList) << 8) | 22u);
        if (!qRef) {
            const auto& bmp = iconBitmap(IconList, 22);
            if (!bmp.empty()) qRef = addMaskSprite((2u << 28) | (static_cast<uint32_t>(IconList) << 8) | 22u, 22, 22, bmp.data());
        }
        if (qRef) drawMaskScaled(*qRef, qX - 9, secY - 9, 18, 18, color(255, 255, 255, static_cast<uint8_t>(145 * alpha / 255)));
    }
}

void drawMusic(const pspapp::App& app, int64_t now) {
    if (!app.musicActive()) {
        fillRect(0, 0, kWidth, kHeight, kMusicBg);
        return;
    }
    const pspapp::MusicView view = app.musicView();
    const auto& tracks = app.musicTracks();
    const size_t index = std::min(view.index, tracks.empty() ? size_t{0} : tracks.size() - 1);
    const auto* cover = showCovers ? coverSlot(app.detail().card.bvid) : nullptr;
    const bool playing = view.state == pspapp::MusicState::Playing && !view.paused;
    const auto panel = app.musicPanel();

    const MusicMotion& m = updateMusicMotion(app.pageKey(), view, panel, cover, showCovers, playing, now);
    drawMusicBackground(m);

    const std::string& title = !tracks.empty() && !tracks[index].title.empty() ? tracks[index].title
                                                                             : app.detail().card.title;

    // Hero album artwork: smoothly morphs size/position across panels and breathes on play/pause.
    const float breath = 1.f - (1.f - m.coverScale.v) * (1.f - 0.55f * m.lyricsMix.v);
    const float drawSize = m.coverSize.v * breath;
    const float drawX = m.coverX.v + (m.coverSize.v - drawSize) * 0.5f;
    const float drawY = m.coverY.v + (m.coverSize.v - drawSize) * 0.5f;
    const float lift = (breath - 0.88f) / 0.12f;
    drawMusicCover(cover, drawX, drawY, drawSize, lift);

    // Cross-faded panels (Main / Queue / Lyrics).
    const float mainMix = std::clamp(1.f - m.lyricsMix.v - m.queueMix.v, 0.f, 1.f);
    if (mainMix > 0.02f) {
        std::string sub = app.detail().card.author;
        if (app.detail().card.title != title && !app.detail().card.title.empty())
            sub = app.detail().card.title + (sub.empty() ? "" : " · " + sub);
        drawMusicControls(app, view, m, title, sub, index, tracks.size(), mainMix);
    }
    if (m.queueMix.v > 0.02f) {
        drawMusicQueue(app, view, m.queueMix.v);
    }
    if (m.lyricsMix.v > 0.02f) {
        const auto a = static_cast<uint8_t>(std::clamp(m.lyricsMix.v, 0.f, 1.f) * 255.f);
        const int yOff = static_cast<int>((1.f - std::clamp(m.lyricsMix.v, 0.f, 1.f)) * 10.f + 0.5f);
        constexpr int x = 28, w = 144;
        drawText(x, 168 + yOff, 0.9f, color(255, 255, 255, a), title, w);
        const std::string status = musicStatus(app, view);
        const uint32_t subCol = status.empty()
            ? color(255, 255, 255, static_cast<uint8_t>(168 * a / 255))
            : color(255, 200, 214, static_cast<uint8_t>(238 * a / 255));
        drawText(x, 187 + yOff, 0.5f, subCol, status.empty() ? app.detail().card.author : status, w);
        drawMusicProgress(x, 205 + yOff, w, view, std::min(m.barHeight.v, 6.f), m.seekTimer > 0.f, a);
        drawMusicTransportCluster(x + w / 2, 232 + yOff, 36, 20.f, 16.f, view, m, a);
        drawMusicLyrics(app, view, now, m.lyricsMix.v);
    }

    constexpr int rx = 228, rw = 224;
    if (panel == pspapp::MusicPanel::Lyrics || (view.lyrics && !view.lyrics->empty() && panel != pspapp::MusicPanel::Queue))
        drawMusicChip(rx + rw, 16, std::string(BTN_SELECT " ") + uiText(app, panel == pspapp::MusicPanel::Lyrics
                      ? pspapp::TextId::music_controls : pspapp::TextId::music_lyrics),
                      panel == pspapp::MusicPanel::Lyrics);
}

void drawDetail(const pspapp::App& app) {
    const auto& detail = app.detail();
    drawDetailTabs(app, 1);

    drawCover(detail.card.bvid, 12, 35, 128, 72, true);
    drawWrapped(151, 32, 0.9f, kText, detail.card.title, 317, 2, 20);
    drawText(151, 75, 0.5f, kPink, "UP " + detail.card.author, 317);
    std::string stats = formatCount(detail.card.views) + " 播放  ·  " + formatCount(detail.danmaku) + " 弹幕";
    drawText(151, 92, 0.5f, kTextDim, stats, 317);

    drawText(12, 113, 0.5f, kPink, std::string(app.preferences().confirmButton()) + " 播放", 74);
    drawText(86, 113, 0.5f, kTextDim, BTN_TRIANGLE " UP主", 74);
    drawText(158, 113, 0.5f, app.currentIsLater() ? kPink : kTextDim,
             app.currentIsLater() ? BTN_SQUARE " 已稍后" : BTN_SQUARE " 稍后", 90);
    drawText(268, 113, 0.5f, kTextDim, formatCount(detail.like) + " 赞 · " + formatCount(detail.favorite) + " 收藏", 200);
    drawWrapped(12, 135, 0.7f, kText, detail.description.empty() ? "暂无简介" : detail.description,
                456, 2, 18);

    fillRect(12, 176, 456, 1, kLine);
    drawText(12, 183, 0.5f, kPink, "分 P  " + std::to_string(detail.pages.size()), 150);
    drawText(120, 183, 0.5f, kTextDim, BTN_UP_DOWN " 选择分集", 250);
    if (!detail.pages.empty()) {
        size_t first = app.detailPart() > 1 ? app.detailPart() - 1 : 0;
        if (detail.pages.size() > 1 && first + 2 > detail.pages.size()) first = detail.pages.size() - 2;
        for (size_t row = 0; row < 2 && first + row < detail.pages.size(); ++row) {
            const size_t index = first + row;
            const int y = 204 + static_cast<int>(row) * 24;
            const bool selected = index == app.detailPart();
            if (selected) fillRect(12, y + 2, 2, 13, kPink);
            drawText(20, y, 0.7f, selected ? kPink : kText,
                     "P" + std::to_string(index + 1) + "  " + detail.pages[index].title, 380);
            drawText(412, y + 2, 0.5f, kTextDim, formatDuration(detail.pages[index].duration), 56);
        }
    } else {
        drawText(12, 204, 0.7f, kText, detail.card.title, 456);
    }
}

void drawDetailMaterial(const pspapp::App& app) {
    // Authentic WiliMini Material Design 2 landscape-native Detail layout: shares every
    // coordinate, surface elevation, rounded card, custom BTN_* icon, and 三连 strip
    // with PlaybackOsd::drawMiniPlayer so loading -> playing is 100% seamless.
    namespace dl = pspapp::detail_layout;
    const auto& detail = app.detail();
    const char* confirm = app.preferences().confirmButton();

    // 1. Flush-left 280x158 (exact 16:9) video card with 1dp Material drop shadow.
    if (shellTheme != ShellTheme::AppleHig) {
        fillRect(dl::kExpVideoX, dl::kExpVideoY + dl::kExpVideoH, dl::kExpVideoW, 1, kMatShadow);
    }
    drawCover(detail.card.bvid, dl::kExpVideoX, dl::kExpVideoY, dl::kExpVideoW, dl::kExpVideoH, true);
    geSprite(TexState{}, dl::kExpVideoX, dl::kExpVideoY + dl::kExpVideoH - 18, dl::kExpVideoW, 18, 0, 0, color(0, 0, 0, 140));
    fillRect(dl::kExpVideoX, dl::kExpVideoY + dl::kExpVideoH - 2, dl::kExpVideoW, 2, color(255, 255, 255, 68));

    const std::string statusLabel = app.busy() ? "正在准备播放…"
        : app.playbackFailed() ? (app.detailAction() == 0 ? ("播放失败  " + std::string(confirm) + " 重试") : "播放失败")
        : (app.detailAction() == 0 ? (std::string(confirm) + " 全屏") : "");
    if (detail.card.duration > 0) {
        const std::string dur = "00:00 / " + formatDuration(detail.card.duration);
        drawText(dl::kExpVideoX + 6, dl::kExpVideoY + dl::kExpVideoH - 17, 0.45f, color(255, 255, 255), dur, 140);
    }
    {
        const int sw = bitmapMeasure(statusLabel, 12);
        drawText(dl::kExpVideoX + dl::kExpVideoW - sw - 6, dl::kExpVideoY + dl::kExpVideoH - 17, 0.45f, color(255, 255, 255), statusLabel, sw + 4);
    }

    // 2. Right-side video header + Material 2 三连 tiles + Primary/Music buttons (x = 296..472).
    drawWrapped(dl::kExpSideX, 4, 0.7f, kText, detail.card.title, dl::kExpSideW, 2, 19);
    drawText(dl::kExpSideX, 46, 0.45f, kText, std::string(BTN_TRIANGLE " ") + detail.card.author, dl::kExpSideW);
    std::string stats;
    if (detail.card.views > 0) stats += formatCount(detail.card.views) + "播放";
    if (detail.danmaku > 0) {
        if (!stats.empty()) stats += "  ";
        stats += formatCount(detail.danmaku) + "弹幕";
    }
    if (!stats.empty()) drawText(dl::kExpSideX, 64, 0.45f, kTextDim, stats, dl::kExpSideW);

    const int activeAction = app.detailAction();
    const bool liked = app.detailLiked();
    const bool coined = app.detailCoins() > 0;
    const bool faved = app.detailFav();
    const int holdPct = app.detailLikeHoldPct();
    const int pulsePct = app.detailLikePulsePct();
    const int pulseKind = app.detailLikePulseKind();

    auto drawTripleCard = [&](int tileIdx, int x, int y, int w, int h, int iconKind, const std::string& val, bool active, bool focused) {
        const bool charging = holdPct > 0;
        const bool pulsing = pulsePct > 0 && (pulseKind == 2 || (pulseKind == 1 && tileIdx == 0));
        drawMaterialCard(x, y, w, h, 4, focused || active || charging || pulsing);
        if (charging) {
            // Subtle translucent pink breathing tint inside the card (no water-level line).
            const uint8_t glowA = static_cast<uint8_t>(16 + (holdPct * 34) / 100);
            geSprite(TexState{}, x + 1, y + 1, w - 2, h - 2, 0, 0, color(251, 114, 153, glowA));
        } else if (pulsing) {
            const float t = static_cast<float>(100 - pulsePct) / 100.0f;
            // Soft translucent Material glow fade inside the card (no square border flash).
            if (t < 0.65f) {
                const float fade = 1.0f - (t / 0.65f);
                const uint8_t bgA = static_cast<uint8_t>(fade * 58.0f);
                geSprite(TexState{}, x + 1, y + 1, w - 2, h - 2, 0, 0, color(251, 114, 153, bgA));
            }
            // Primary expanding hollow shockwave ring (strictly clipped inside the 56x36 card!).
            if (t < 0.78f) {
                const float u = t / 0.78f;
                const float ease = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
                const float rad = 5.0f + ease * 27.0f;
                const float thick = 2.8f - u * 2.3f;
                const uint8_t ringA = static_cast<uint8_t>((1.0f - u) * 225.0f);
                drawClippedShockwaveRing(static_cast<float>(x + w / 2), static_cast<float>(y + 11),
                                         rad, thick, color(251, 114, 153, ringA),
                                         x + 1, y + 1, w - 2, h - 2);
            }
            // Secondary warm-gold inner shimmer ring for triple-like.
            if (pulseKind == 2 && t > 0.08f && t < 0.82f) {
                const float u = (t - 0.08f) / 0.74f;
                const float ease = 1.0f - (1.0f - u) * (1.0f - u);
                const float rad = 4.0f + ease * 21.0f;
                const float thick = 1.8f - u * 1.4f;
                const uint8_t ringA = static_cast<uint8_t>((1.0f - u) * 175.0f);
                drawClippedShockwaveRing(static_cast<float>(x + w / 2), static_cast<float>(y + 11),
                                         rad, thick, color(255, 196, 82, ringA),
                                         x + 1, y + 1, w - 2, h - 2);
            }
        }
        int jx = 0, jy = 0;
        if (charging && holdPct >= 35) {
            static const int kJitterX[4] = {-1, 1, 0, -1};
            static const int kJitterY[4] = {0, -1, 1, 0};
            const int phase = ((holdPct / 4) + tileIdx) & 3;
            jx = kJitterX[phase];
            jy = kJitterY[phase];
        }
        const float scale = (charging || pulsing) ? detailTripleSpringScale(charging ? holdPct : 0, pulsing ? pulsePct : 0) : 1.0f;
        const uint32_t iconCol = (active || focused || charging || pulsing) ? kPink : kText;
        const uint32_t valCol = (active || focused || charging || pulsing) ? kText : kTextDim;
        drawDetailVectorIcon(iconKind, x + (w - 14) / 2 + jx, y + 4 + jy, iconCol, scale);
        drawText(x, y + 19, 0.45f, valCol, val, w, true);
    };
    drawTripleCard(0, dl::kExpSideX, 86, 56, 36, 0, formatCount(detail.like), liked, activeAction == 1);
    drawTripleCard(1, dl::kExpSideX + 60, 86, 56, 36, 1, formatCount(detail.coin), coined, activeAction == 2);
    drawTripleCard(2, dl::kExpSideX + 120, 86, 56, 36, 2, formatCount(detail.favorite), faved, activeAction == 3);

    auto drawActionBtn = [&](int x, int y, int w, int h, const std::string& label, bool primary, bool focused = false) {
        const uint32_t bg = primary ? kPink : (focused ? kMatPrimaryContainer : kPanelRaised);
        const uint32_t fg = primary ? kMatOnPrimary : (focused ? kMatOnPrimaryContainer : kText);
        if ((primary || focused) && shellTheme != ShellTheme::AppleHig) {
            fillRounded(x, y + 1, w, h, shellRadius(4), kMatShadow);
        }
        fillRounded(x, y, w, h, shellRadius(4), bg);
        drawText(x, y + (h - 14) / 2, 0.45f, fg, label, w, true);
    };
    if (holdPct > 0) {
        fillRounded(dl::kExpSideX, 130, dl::kExpSideW, 24, shellRadius(4), kMatPrimaryContainer);
        const int barW = std::max(4, (dl::kExpSideW * holdPct) / 100);
        fillRounded(dl::kExpSideX, 130, barW, 24, shellRadius(4), color(251, 114, 153, 88));
        drawText(dl::kExpSideX, 135, 0.45f, kPink, "长按一键三连…", dl::kExpSideW, true);
    } else {
        drawActionBtn(dl::kExpSideX, 130, 85, 24, activeAction == 0 ? (std::string(confirm) + " 全屏") : "全屏", activeAction == 0);
        drawActionBtn(dl::kExpSideX + 91, 130, 85, 24, BTN_SELECT " 音乐", false, activeAction == 4);
    }

    // 3. Full-width Material 2 Tab Bar (y = 166..190): [ 合集 ] | 简介 | 评论 | 推荐
    {
        fillRect(0, dl::kExpTabY, dl::kScreenW, dl::kTabH, kPanel);
        fillRect(0, dl::kExpTabY, dl::kScreenW, 1, kLine);
        const bool hasCol = !detail.collection.episodes.empty();
        int tx = dl::kMarginX;
        auto drawTab = [&](const char* label, bool active) {
            const int tw = bitmapMeasure(label, 14) + 12;
            drawText(tx + 6, dl::kExpTabY + 3, 0.7f, active ? kPink : kTextDim, label, tw, false);
            if (active) fillRect(tx + 4, dl::kExpTabY + dl::kTabH - 2, tw - 8, 2, kPink);
            tx += tw + 12;
        };
        if (hasCol) drawTab("合集", false);
        drawTab("简介", true);
        drawTab("评论", false);
        drawTab("推荐", false);
        const std::string cue = BTN_L BTN_R " 切页  " BTN_DOWN " 下翻";
        const int cw = bitmapMeasure(cue, 12);
        drawText(dl::kScreenW - dl::kMarginX - cw, dl::kExpTabY + 4, 0.45f, kTextDim, cue, cw + 4);
        if (shellTheme == ShellTheme::AppleHig) fillRect(0, dl::kExpTabY + dl::kTabH - 1, dl::kScreenW, 1, kLine);
        else drawMaterialShadowDown(0, dl::kExpTabY + dl::kTabH, dl::kScreenW);
    }

    // 4. Full-width elevated Material 2 [简介] card below tabs (x = 8..472, w = 464).
    drawMaterialCard(dl::kMarginX, dl::kExpContentY, dl::kContentW, 58, 4, false);
    const std::string desc = detail.description.empty()
        ? (app.busy() ? "正在加载视频详情与评论…" : "暂无视频简介")
        : detail.description;
    drawWrapped(dl::kMarginX + 10, dl::kExpContentY + 4, 0.45f, kText, desc, dl::kContentW - 20, dl::kExpDescLines, dl::kDescLineH);
}

void drawMine(const pspapp::App& app) {
    const auto &auth = app.auth();
    const bool mat = app.preferences().shellLayout();
    const int left = mat ? 54 : 39;
    const int span = mat ? 414 : 428;
    const bool selected = app.selection() == 0 && app.focusArea() == pspapp::FocusArea::Content;
    const bool signedIn = auth.state == pspapp::AuthState::SignedIn;
    if (mat) {
        drawMaterialCard(left, 34, span, 48, 4, selected);
        drawDisc(left + 22, 58, 14, selected ? kPink : kMatPrimaryContainer);
        const std::string badge = signedIn && !auth.name.empty() ? auth.name : "B";
        size_t pos = 0;
        const uint32_t cp = bitmapNext(badge, pos);
        const std::string initial = cp < 0x80 ? std::string(1, static_cast<char>(cp)) : badge.substr(0, pos);
        drawText(left + 8, 50, 0.9f, selected ? kMatOnPrimary : kMatOnPrimaryContainer, initial, 28, true);
        drawText(left + 44, 40, 0.7f, selected ? kPink : kText,
                 signedIn ? "账号 · " + (auth.name.empty() ? auth.mid : auth.name) : "账号 · 扫码登录",
                 span - 52);
        drawText(left + 44, 60, 0.5f, kTextDim,
                 pspapp::authStateMessage(auth.state, app.preferences().confirmWithCircle), span - 52);
    } else {
        if (selected)
            fillRect(33, 32, 2, 34, kPink);
        drawText(39, 31, 0.7f, selected ? kPink : kText,
                 signedIn ? "账号 · " + (auth.name.empty() ? auth.mid : auth.name) : "账号 · 扫码登录",
                 428);
        drawText(39, 52, 0.5f, kTextDim,
                 pspapp::authStateMessage(auth.state, app.preferences().confirmWithCircle), 428);
        fillRect(39, 77, 428, 1, kLine);
    }
    drawText(left, mat ? 88 : 83, 0.5f, kTextDim, "观看历史 / 稍后观看 · 本地记录", span);
    const size_t total = app.history().size() + app.later().size();
    if (!total) {
        if (mat) drawMaterialCard(left, 108, span, 76, 4, false);
        drawText(mat ? left + 14 : left, 124, 0.7f, kText, "还没有本地记录", span - 28);
        drawText(mat ? left + 14 : left, 150, 0.5f, kTextDim, "播放后保存历史；详情页按 " BTN_SQUARE " 加入稍后观看。", span - 28);
        return;
    }
    const size_t selection = app.selection() ? app.selection() - 1 : 0;
    const size_t first = selection > 1 ? selection - 1 : 0;
    for (size_t row = 0; row < 2 && first + row < total; ++row) {
        const size_t index = first + row;
        const bool history = index < app.history().size();
        const auto &entry =
            history ? app.history()[index] : app.later()[index - app.history().size()];
        const int y = (mat ? 106 : 104) + int(row) * 72;
        const bool active =
            index + 1 == app.selection() && app.focusArea() == pspapp::FocusArea::Content;
        if (mat) {
            drawMaterialCard(left, y, span, 64, 4, active);
            drawCover(entry.bvid, left + 6, y + 4, 100, 56);
            drawWrapped(left + 114, y + 5, 0.7f, active ? kPink : kText, entry.title, span - 122, 2, 18);
            drawText(left + 114, y + 44, 0.5f, kTextDim,
                     std::string(history ? "历史 · " : "稍后 · ") + entry.author + " · " +
                         formatDuration(entry.duration),
                     span - 122);
        } else {
            if (active)
                fillRect(33, y, 2, 56, kPink);
            drawCover(entry.bvid, 39, y, 100, 56);
            drawWrapped(147, y, 0.7f, active ? kPink : kText, entry.title, 320, 2, 18);
            drawText(147, y + 40, 0.5f, kTextDim,
                     std::string(history ? "历史 · " : "稍后 · ") + entry.author + " · " +
                         formatDuration(entry.duration),
                     320);
        }
    }
}

void drawLogin(const pspapp::App &app) {
    using pspapp::AuthState;
    const auto &auth = app.auth();
    const bool mat = app.preferences().shellLayout();
    if (mat) {
        drawMaterialAppBar(0, kWidth, 32, kMatAppBar);
        drawText(20, 7, 0.83f, kMatOnAppBar, "账号登录", 440);
        drawMaterialCard(16, 46, 448, 200, 4, false);
    } else {
        drawText(20, 12, 0.83f, kText, "账号登录", 440);
        fillRect(20, 39, 440, 1, kLine);
    }
    const bool signedIn = auth.state == AuthState::SignedIn || auth.state == AuthState::Restored;
    if (signedIn) {
        drawText(28, 68, 0.83f, kText, auth.name.empty() ? "Bilibili 账号" : auth.name, 424);
        drawText(28, 102, 0.7f, kTextDim, "UID " + auth.mid, 424);
        drawText(28, 136, 0.7f, kPink,
                 pspapp::authStateMessage(auth.state, app.preferences().confirmWithCircle), 424);
        drawText(28, 198, 0.5f, kTextDim, "观看历史与稍后观看仍保存在本机", 424);
        drawText(28, 224, 0.5f, kTextDim,
                 BTN_SQUARE " 退出本机账号    " BTN_TRIANGLE " 检查登录状态    " + std::string(app.preferences().backButton()) + " 返回", 424);
    } else {
        if (auth.qrSize > 0 && !auth.qr.empty() && auth.state != AuthState::QrExpired) {
            const int scale = std::min(3, 176 / (auth.qrSize + 8));
            const int width = (auth.qrSize + 8) * scale;
            const int x = 28 + (184 - width) / 2, y = 59 + (184 - width) / 2;
            fillRect(x, y, width, width, color(255, 255, 255));
            for (int row = 0; row < auth.qrSize; ++row)
                for (int col = 0; col < auth.qrSize; ++col)
                    if (auth.qr[row * auth.qrSize + col])
                        fillRect(x + (col + 4) * scale, y + (row + 4) * scale, scale, scale,
                                 kBlack);
        } else {
            drawWrapped(36, 112, 0.7f, kTextDim,
                        app.busy() ? "正在获取二维码…" : BTN_TRIANGLE " 获取新的二维码", 168, 3, 22);
        }
        drawWrapped(234, 64, 0.7f, kText,
                    pspapp::authStateMessage(auth.state, app.preferences().confirmWithCircle), 218, 3, 23);
        if (!app.authError())
            drawWrapped(234, 158, 0.5f, kTextDim, "手机扫码并确认后，将保存登录状态。", 218, 3, 18);
        drawText(234, 224, 0.5f, kPink,
                 BTN_TRIANGLE " 刷新    " + std::string(app.preferences().backButton()) + " 返回", 218);
    }
    if (app.authError())
        drawWrapped(signedIn ? 28 : 234, signedIn ? 158 : 141, 0.5f, kPink,
                    pspapp::errorMessage(app.authError()), 218, 3, 16);
}

void drawSearch(const pspapp::App& app) {
    using pspapp::SearchView;
    const bool contentFocus = app.focusArea() == pspapp::FocusArea::Content;
    const bool mat = app.preferences().shellLayout();
    const int left = mat ? 54 : 39;
    const int span = mat ? 414 : 428;
    auto mark = [&](size_t index, int y, int height) {
        const bool selected = contentFocus && app.selection() == index;
        if (selected && !mat) fillRect(33, y + 2, 2, height, kPink);
        return selected ? kPink : kText;
    };
    if (app.searchView() == SearchView::History) {
        drawText(left, 31, 0.5f, kTextDim, "最近搜索 · 仅保存在本机", span);
        const auto& history = app.searchHistory();
        if (history.empty()) {
            if (mat) drawMaterialCard(left, 68, span, 72, 4, false);
            drawText(mat ? left + 14 : left, 80, 0.7f, kText, "还没有搜索历史", span - 28);
            drawText(mat ? left + 14 : left, 105, 0.5f, kTextDim,
                     BTN_SQUARE " 输入关键词，或 " + std::string(app.preferences().backButton()) + " 返回查看热搜", span - 28);
        }
        for (size_t i = 0; i < history.size() && i < 8; ++i) {
            const int y = 54 + static_cast<int>(i) * 24;
            const bool selected = contentFocus && app.selection() == i;
            if (mat) {
                fillRect(left, y - 2, span, 21, selected ? kMatPrimaryContainer : kPanel);
                drawText(left + 12, y, 0.7f, selected ? kMatOnPrimaryContainer : kText, history[i], span - 24);
            } else {
                drawText(39, y, 0.7f, mark(i, y, 14), history[i], 428);
            }
        }
        return;
    }
    if (app.searchView() == SearchView::Landing) {
        std::string preview;
        for (size_t i = 0; i < app.searchHistory().size() && i < 2; ++i) {
            if (!preview.empty()) preview += "  ·  ";
            preview += app.searchHistory()[i];
        }
        if (mat) {
            const bool selSearch = contentFocus && app.selection() == 0;
            drawMaterialCard(left, 34, span, 26, 4, selSearch);
            drawLineIcon(IconSearch, left + 8, 36, 22, selSearch ? kPink : kTextDim);
            drawText(left + 34, 39, 0.7f, selSearch ? kPink : kText,
                     "搜索视频 · 按 " + std::string(app.preferences().confirmButton()) + " 输入关键词", span - 44);

            const bool selHist = contentFocus && app.selection() == 1;
            fillRounded(left, 66, span, 23, shellRadius(4), selHist ? kMatPrimaryContainer : kPanelRaised);
            drawText(left + 10, 71, 0.5f, selHist ? kMatOnPrimaryContainer : kTextDim, "历史", 44);
            drawText(left + 58, 70, 0.7f, selHist ? kMatOnPrimaryContainer : kText,
                     preview.empty() ? "暂无记录 · " + std::string(app.preferences().confirmButton()) + " 查看" : preview,
                     span - 68);

            drawText(left, 95, 0.5f, kPink, "热搜", 80);
            const auto& topics = app.searchTopics();
            if (topics.empty()) {
                drawMaterialCard(left, 114, span, 68, 4, false);
                drawText(left + 14, 126, 0.7f, kTextDim, app.busy() ? "正在载入热搜…" : "热搜暂不可用", span - 28);
                drawText(left + 14, 150, 0.5f, kTextDim, BTN_SQUARE " 仍可输入关键词搜索", span - 28);
            }
            const size_t selected = app.selection() >= 2 ? app.selection() - 2 : 0;
            const size_t first = selected > 2 ? selected - 2 : 0;
            for (size_t row = 0; row < 3 && first + row < topics.size(); ++row) {
                const size_t i = first + row;
                const int y = 113 + static_cast<int>(row) * 46;
                const bool active = contentFocus && app.selection() == i + 2;
                drawMaterialCard(left, y, span, 41, 4, active);
                drawDisc(left + 18, y + 20, 10, i < 3 ? kPink : kMatPrimaryContainer);
                char rank[12];
                std::snprintf(rank, sizeof(rank), "%u", static_cast<unsigned>(i + 1));
                drawText(left + 8, y + 14, 0.5f, i < 3 ? kMatOnPrimary : kMatOnPrimaryContainer, rank, 20, true);
                drawWrapped(left + 36, y + 4, 0.7f, active ? kPink : kText, topics[i].title, span - 46, 2, 17);
            }
            return;
        }
        drawText(39, 34, 0.7f, mark(0, 34, 15),
                 "搜索视频 · 按 " + std::string(app.preferences().confirmButton()) + " 输入关键词", 428);
        fillRect(39, 56, 428, 1, kLine);
        drawText(39, 64, 0.5f, kTextDim, "历史", 48);
        drawText(95, 63, 0.7f, mark(1, 63, 15),
                 preview.empty() ? "暂无记录 · " + std::string(app.preferences().confirmButton()) + " 查看" : preview, 372);
        drawText(39, 95, 0.5f, kPink, "热搜", 80);
        const auto& topics = app.searchTopics();
        if (topics.empty()) {
            drawText(39, 124, 0.7f, kTextDim, app.busy() ? "正在载入热搜…" : "热搜暂不可用", 428);
            drawText(39, 150, 0.5f, kTextDim, BTN_SQUARE " 仍可输入关键词搜索", 428);
        }
        const size_t selected = app.selection() >= 2 ? app.selection() - 2 : 0;
        const size_t first = selected > 2 ? selected - 2 : 0;
        for (size_t row = 0; row < 3 && first + row < topics.size(); ++row) {
            const size_t i = first + row;
            const int y = 115 + static_cast<int>(row) * 43;
            const uint32_t shade = mark(i + 2, y, 30);
            char rank[12];
            std::snprintf(rank, sizeof(rank), "%02u", static_cast<unsigned>(i + 1));
            drawText(39, y, 0.7f, i < 3 ? kPink : kTextDim, rank, 25);
            drawWrapped(70, y, 0.7f, shade, topics[i].title, 397, 2, 18);
        }
        return;
    }
    drawText(left, 31, 0.5f, app.searchError().empty() ? kTextDim : kPink,
             app.searchError().empty() ? "关键词：" + app.query() : app.searchError() + " · " BTN_TRIANGLE " 重试",
             span - 80);
    drawText(left + span - 77, 31, 0.5f, kTextDim, std::to_string(app.cards().size()) + " 条", 77);
    const auto& cards = app.cards();
    if (cards.empty()) {
        if (mat) drawMaterialCard(left, 76, span, 76, 4, false);
        drawText(mat ? left + 14 : left, 91, 0.7f, kText, app.busy() ? "正在搜索…" :
                 app.searchError().empty() ? ("没有找到相关" + std::string(pspapp::searchTypeLabel(app.searchType()))) : "搜索未完成", span - 28);
        drawWrapped(mat ? left + 14 : left, 117, 0.5f, kTextDim,
                    app.searchError().empty() ? BTN_L " " BTN_R " 切换分类，" BTN_SQUARE " 修改关键词，" + std::string(app.preferences().backButton()) + " 返回搜索" : app.searchError(),
                    span - 28, 3, 16);
        return;
    }
    const size_t first = app.selection() > 2 ? app.selection() - 2 : 0;
    for (size_t row = 0; row < 3 && first + row < cards.size(); ++row) {
        const size_t i = first + row;
        const auto& card = cards[i];
        const int y = (mat ? 52 : 56) + static_cast<int>(row) * (mat ? 67 : 65);
        const bool active = contentFocus && app.selection() == i;
        const std::string meta = card.seasonId != 0
            ? card.author
            : (card.author + " · " + formatCount(card.views) + " · " + formatDuration(card.duration));
        if (mat) {
            drawMaterialCard(left, y, span, 62, 4, active);
            drawCover(card.bvid, left + 6, y + 3, 100, 56);
            drawWrapped(left + 114, y + 4, 0.7f, active ? kPink : kText, card.title, span - 122, 2, 18);
            drawText(left + 114, y + 43, 0.5f, kTextDim, meta, span - 122);
        } else {
            const uint32_t shade = mark(i, y, 54);
            drawCover(card.bvid, 39, y, 100, 56);
            drawWrapped(147, y, 0.7f, shade, card.title, 320, 2, 18);
            drawText(147, y + 40, 0.5f, kTextDim, meta, 320);
        }
    }
}

void drawUtility(const pspapp::App& app) {
    using pspapp::Screen;
    const auto locale = app.preferences().locale;
    const bool mat = app.preferences().shellLayout();
    const int left = mat ? 54 : 39;
    const int span = mat ? 414 : 428;
    if (app.screen() == Screen::Settings) {
        const pspapp::TextId labels[] = {
            pspapp::TextId::settings_theme, pspapp::TextId::settings_home_style,
            pspapp::TextId::settings_body_size,
            pspapp::TextId::settings_covers, pspapp::TextId::settings_repeat,
            pspapp::TextId::settings_playback_buffer,
            pspapp::TextId::settings_skip_nonref,
            pspapp::TextId::settings_me_backend, pspapp::TextId::settings_cpu_clock,
            pspapp::TextId::settings_confirm_button,
            pspapp::TextId::settings_language, pspapp::TextId::settings_input_method,
            pspapp::TextId::settings_log_level,
            pspapp::TextId::settings_log_files, pspapp::TextId::settings_wifi,
            pspapp::TextId::settings_update, pspapp::TextId::settings_about};
        const auto& preferences = app.preferences();
        const std::string meBackend = pspapp::text(
            preferences.meBackend == pspapp::MeBackend::CustomCore ? pspapp::TextId::value_me_custom_core
                                                                   : pspapp::TextId::value_me_mist, locale);
        // A saved change only takes effect after the loader picks the other bridge PRX.
        const bool meRestart = app.activeMeBackend() >= 0 &&
            app.activeMeBackend() != static_cast<int>(preferences.meBackend);
        const std::string values[] = {pspapp::text(preferences.darkTheme ? pspapp::TextId::value_dark
                                                                         : pspapp::TextId::value_light, locale),
            pspapp::text(preferences.appleHig() ? pspapp::TextId::value_home_apple_hig
                         : preferences.aero() ? pspapp::TextId::value_home_aero
                         : preferences.material() ? pspapp::TextId::value_home_material
                         : preferences.metro() ? pspapp::TextId::value_home_metro
                         : preferences.tileHome() ? pspapp::TextId::value_home_tiles
                                                  : pspapp::TextId::value_home_classic, locale),
            std::to_string(preferences.bodySize) + " px",
            pspapp::text(preferences.showCovers ? pspapp::TextId::value_on_demand
                                               : pspapp::TextId::value_off, locale),
            pspapp::text(preferences.slowRepeat ? pspapp::TextId::value_slow
                                                : pspapp::TextId::value_standard, locale),
            pspapp::formatText(pspapp::TextId::value_buffer, locale,
                {{"frames", std::to_string(preferences.playbackBufferFrames)}}),
            pspapp::text(preferences.skipNonRefFrames ? pspapp::TextId::value_log_files_on
                                                        : pspapp::TextId::value_off, locale),
            meRestart ? pspapp::formatText(pspapp::TextId::value_me_restart, locale, {{"backend", meBackend}})
                      : meBackend,
            pspapp::formatText(pspapp::TextId::value_cpu_clock, locale,
                {{"mhz", std::to_string(preferences.cpuClockMhz)}}),
            pspapp::formatText(pspapp::TextId::value_confirm, locale,
                {{"button", preferences.confirmButton()}}),
            pspapp::text(locale == pspapp::Locale::ZhHans ? pspapp::TextId::value_language_zh
                                                          : pspapp::TextId::value_language_en, locale),
            pspapp::text(preferences.inputMethod == pspapp::InputMethod::Pinyin ? pspapp::TextId::value_input_pinyin
                                                                                : pspapp::TextId::value_input_system, locale),
            preferences.logLevel == pspapp::LogVerbosity::Error ? "ERROR"
                : preferences.logLevel == pspapp::LogVerbosity::Warn ? "WARN"
                : preferences.logLevel == pspapp::LogVerbosity::Debug ? "DEBUG" : "INFO",
            pspapp::text(preferences.saveLogFiles ? pspapp::TextId::value_log_files_on : pspapp::TextId::value_off, locale),
            pspapp::text(pspapp::TextId::value_system_connect, locale),
            pspapp::text(pspapp::TextId::value_check, locale),
            pspapp::text(pspapp::TextId::value_view, locale)};
        if (mat) {
            if (shellTheme == ShellTheme::AppleHig)
                fillRounded(48, 30, 426, 215, 8, kPanel);
            else
                fillRect(43, 30, 437, 217, kPanel);
        }
        const size_t end = std::min(static_cast<size_t>(pspapp::SettingItem::Count),
                                    app.settingsScroll() + pspapp::settingsVisibleRows);
        for (size_t i = app.settingsScroll(); i < end; ++i) {
            const int y = 32 + static_cast<int>(i - app.settingsScroll()) * 18;
            const bool selected = app.settingSelection() == i;
            if (mat) {
                if (shellTheme == ShellTheme::Aero) {
                    if (selected) {
                        drawAeroGlassBar(44, y - 1, 435, 18, kMatAppBar | 0xff000000u, kMatPrimaryContainer | 0xff000000u);
                        drawOutlineClipped(44, y - 1, 435, 18, 1, kMatFocusRing, 0, kHeight);
                    }
                } else if (shellTheme == ShellTheme::AppleHig) {
                    if (i + 1 < end) fillRect(58, y + 16, 408, 1, kLine);
                    if (selected) fillRounded(50, y - 1, 422, 18, 5, kMatPrimaryContainer);
                } else if (selected) {
                    fillRect(43, y - 1, 437, 18, kMatPrimaryContainer);
                }
                drawText(56, y, 0.7f, kText, pspapp::text(labels[i], locale), 240);
                drawText(304, y, 0.7f, selected ? kPink : kTextDim, values[i], 158);
                continue;
            }
            if (preferences.tileHome()) {
                // Tile theme: the selected row becomes an accent tile.
                if (preferences.metro()) {
                    if (selected) drawSelection(33, y - 1, 436, 18, 0, kHeight);
                    drawText(39, y, 0.7f, kText, pspapp::text(labels[i], locale), 250);
                    drawText(300, y, 0.7f, selected ? kPink : kTextDim, values[i], 168);
                } else {
                    // Tiles style: the selected row becomes an accent tile.
                    if (selected) fillRect(33, y - 1, 436, 18, kTilePalette[0]);
                    drawText(39, y, 0.7f, selected ? color(255, 255, 255) : kText, pspapp::text(labels[i], locale), 250);
                    drawText(300, y, 0.7f, selected ? color(255, 255, 255) : kTextDim, values[i], 168);
                }
                continue;
            }
            if (selected) fillRect(33, y + 2, 2, 13, kPink);
            drawText(39, y, 0.7f, kText, pspapp::text(labels[i], locale), 250);
            drawText(300, y, 0.7f, selected ? kPink : kTextDim, values[i], 168);
        }
    } else if (app.screen() == Screen::Update) {
        const auto snap = app.updateSnapshot();
        const std::string confirm = app.preferences().confirmButton();
        const std::string back = app.preferences().backButton();
        drawText(left, 36, 0.5f, kTextDim, uiText(app, pspapp::TextId::update_current, {{"version", app.updateVersion()}}), span);
        drawText(left, 50, 0.5f, kPink, uiText(app, pspapp::TextId::update_channel, {{"name", app.updateChannelName()}}), span);
        using pspapp::UpdateState;
        switch (snap.state) {
            case UpdateState::Idle:
                drawText(left, 70, 0.7f, kText, uiText(app, pspapp::TextId::update_idle, {{"confirm", confirm}}), span);
                break;
            case UpdateState::Checking:
                drawText(left, 70, 0.7f, kText, pspapp::text(pspapp::TextId::update_checking, locale), span);
                break;
            case UpdateState::UpToDate:
                drawText(left, 70, 0.7f, kText, pspapp::text(pspapp::TextId::update_uptodate, locale), span);
                break;
            case UpdateState::Available:
                drawText(left, 66, 0.7f, kPink, uiText(app, pspapp::TextId::update_available,
                         {{"tag", snap.tag}, {"source", snap.source}}), span);
                drawWrapped(left, 92, 0.5f, kTextDim, snap.notes, span, 8, 14);
                drawText(left, 226, 0.7f, kText, uiText(app, pspapp::TextId::update_confirm,
                         {{"confirm", confirm}, {"back", back}}), span);
                break;
            case UpdateState::Downloading: {
                const unsigned percent = snap.total ? static_cast<unsigned>(snap.done * 100 / snap.total) : 0;
                drawText(left, 70, 0.7f, kText, uiText(app, pspapp::TextId::update_downloading,
                         {{"percent", std::to_string(percent)}, {"done", std::to_string(snap.done / 1024)},
                          {"total", std::to_string(snap.total / 1024)}}), span);
                const int filled = static_cast<int>(snap.total ? snap.done * span / snap.total : 0);
                if (mat) {
                    fillRounded(left, 104, span, 6, 3, kLine);
                    if (filled > 0) fillRounded(left, 104, std::max(filled, 6), 6, 3, kPink);
                } else {
                    fillRect(left, 104, span, 8, kLine);
                    fillRect(left, 104, filled, 8, kPink);
                }
                break;
            }
            case UpdateState::Staging:
                drawText(left, 70, 0.7f, kText, pspapp::text(pspapp::TextId::update_staging, locale), span);
                break;
            case UpdateState::Ready:
                drawText(left, 70, 0.7f, kPink, uiText(app, pspapp::TextId::update_ready, {{"confirm", confirm}}), span);
                break;
            case UpdateState::Failed:
                drawText(left, 70, 0.7f, kPink, uiText(app, pspapp::TextId::update_failed, {{"reason", snap.error}}), span);
                drawText(left, 96, 0.7f, kText, uiText(app, pspapp::TextId::update_retry, {{"confirm", confirm}}), span);
                break;
        }
    } else if (app.screen() == Screen::About) {
        if (mat) drawMaterialCard(left, 35, span, 148, 4, false);
        const int tx = mat ? left + 14 : left;
        const int tw = mat ? span - 28 : span;
        drawText(tx, 41, 0.9f, kText, "WiliMini", tw);
        drawText(tx, 68, 0.5f, kTextDim, app.buildVersion(), tw);
        drawText(tx, 99, 0.7f, kText, pspapp::text(pspapp::TextId::about_design, locale), tw);
        drawText(tx, 127, 0.7f, kText, pspapp::text(pspapp::TextId::about_reference, locale), tw);
        drawText(tx, 155, 0.5f, kTextDim, pspapp::text(pspapp::TextId::about_font, locale), tw);
        if (mat) {
            drawMaterialCard(left, 198, span, 32, 4, true);
            drawText(left + 14, 206, 0.7f, kPink, uiText(app, pspapp::TextId::about_license,
                     {{"confirm", app.preferences().confirmButton()}}), span - 28);
        } else {
            fillRect(39, 188, 428, 1, kLine);
            fillRect(33, 209, 2, 16, kPink);
            drawText(39, 206, 0.7f, kPink, uiText(app, pspapp::TextId::about_license,
                     {{"confirm", app.preferences().confirmButton()}}), 428);
        }
    } else if (app.screen() == Screen::Licenses) {
        constexpr size_t perPage = pspapp::settingsLicensesPerPage;
        const size_t total = pspapp::settingsLicenseCount;
        const size_t cur = std::min(app.licenseSelection(), total > 0 ? total - 1 : 0);
        const size_t page = cur / perPage;
        const size_t pages = (total + perPage - 1) / perPage;
        const size_t start = page * perPage;
        const size_t end = std::min(total, start + perPage);
        drawText(left, mat ? 33 : 31, 0.5f, kTextDim, pspapp::text(pspapp::TextId::licenses_title, locale), span);
        if (mat) drawMaterialCard(left, 50, span, 196, 4, false);
        for (size_t i = start; i < end; ++i) {
            const int y = 54 + static_cast<int>(i - start) * 23;
            const bool selected = cur == i;
            if (mat) {
                if (selected) {
                    fillRect(left + 1, y - 2, span - 2, 20, kMatPrimaryContainer);
                }
                drawText(left + 14, y, 0.7f, selected ? kMatOnPrimaryContainer : kText, pspapp::settingsLicenses[i].title, span - 24);
            } else {
                if (selected) fillRect(33, y + 3, 2, 16, kPink);
                drawText(39, y, 0.7f, selected ? kPink : kText, pspapp::settingsLicenses[i].title, 428);
            }
        }
        if (pages > 1) {
            const int trackY = 54, trackH = 186;
            const int thumbH = std::max(24, trackH / static_cast<int>(pages));
            const int thumbY = trackY + static_cast<int>(page) * (trackH - thumbH) / static_cast<int>(pages - 1);
            const int trackX = left + span - 4;
            fillRect(trackX, trackY, 2, trackH, kLine);
            fillRect(trackX, thumbY, 2, thumbH, kPink);
        }
    }
}

const std::vector<std::string>& licenseLines(const pspapp::App& app) {
    static std::string cachedText;
    static int cachedSize = 0;
    static int cachedWidth = 0;
    static std::vector<std::string> lines;
    const int width = app.preferences().shellLayout() ? 414 : 428;
    if (cachedText != app.licenseText() || cachedSize != app.preferences().bodySize || cachedWidth != width) {
        cachedText = app.licenseText();
        cachedSize = app.preferences().bodySize;
        cachedWidth = width;
        lines = textLines(cachedText, cachedSize, width);
    }
    return lines;
}

void drawLicenseText(const pspapp::App& app) {
    const bool mat = app.preferences().shellLayout();
    const int left = mat ? 54 : 39;
    const int span = mat ? 414 : 428;
    drawText(left, mat ? 33 : 31, 0.5f, kTextDim, pspapp::settingsLicenses[app.licenseSelection()].title, span);
    const auto& lines = licenseLines(app);
    const int height = app.preferences().bodySize + 4;
    const int first = app.documentScroll() / height;
    for (int line = first; line < static_cast<int>(lines.size()); ++line) {
        const int y = 53 + line * height - app.documentScroll();
        if (y >= 246) break;
        drawText(left, y, 0.7f, kText, lines[line], span, false, 53, 246);
    }
}

#if BILI_EXTENDED_FEATURES
void drawPgcFilterOverlay(const pspapp::App& app) {
    const auto& ui = app.pgcFilterUi();
    const auto& types = pspapp::pgcIndexTypes();
    const int tabIdx = std::max(0, std::min(static_cast<int>(types.size()) - 1, ui.tabIndex));
    const std::string activeType = types[static_cast<size_t>(tabIdx)].id;
    const std::string activeName = types[static_cast<size_t>(tabIdx)].name;
    const uint32_t white = color(255, 255, 255);
    const bool mat = app.preferences().shellLayout();

    blendRect(0, 0, kWidth, 247, kBlack, 155);
    if (mat) {
        fillRounded(10, 9, 464, 236, shellRadius(4), kMatShadowStrong);
        drawMaterialOutlinedRect(8, 6, 464, 238, 4, kLine, kPanel);
        fillRect(9, 7, 462, 30, kMatAppBar);
        drawMaterialShadowDown(9, 37, 462);
    } else {
        fillRect(8, 6, 464, 238, kPanel);
        fillRect(8, 6, 464, 2, kPink);
        fillRect(8, 8, 1, 236, kLine);
        fillRect(471, 8, 1, 236, kLine);
        fillRect(8, 243, 464, 1, kLine);
    }

    // Top category tabs (mirrors wiliwili IndexView AutoTabFrame).
    drawText(13, 15, 0.5f, mat ? kMatAppBarDim : kTextDim, BTN_L, 26);
    drawText(444, 15, 0.5f, mat ? kMatAppBarDim : kTextDim, BTN_R, 26);
    int tx = 42;
    for (size_t i = 0; i < types.size(); ++i) {
        const bool active = static_cast<int>(i) == tabIdx;
        const int tw = bitmapMeasure(types[i].name, 12) + 14;
        if (tx + tw > 440) break;
        if (mat) {
            const bool dark = app.preferences().darkTheme;
            drawText(tx, 15, 0.5f, active ? (dark ? kPink : kMatOnAppBar) : kMatAppBarDim, types[i].name, tw, true);
            if (active) fillRect(tx, 35, tw, 2, dark ? kPink : kMatOnAppBar);
        } else if (active) {
            fillRect(tx, 12, tw, 21, kPink);
            drawText(tx, 16, 0.5f, white, types[i].name, tw, true);
        } else {
            fillRect(tx, 12, tw, 21, kPanelRaised);
            drawText(tx, 16, 0.5f, kText, types[i].name, tw, true);
        }
        tx += tw + 6;
    }
    if (!mat) fillRect(14, 37, 452, 1, kLine);

    const auto* cond = app.pgcCondition(activeType);
    if (!cond || cond->filters.empty()) {
        const std::string msg = app.busy()
            ? ("正在载入 " + activeName + " 筛选项…")
            : ("筛选项载入失败 · 按 " BTN_TRIANGLE " 重试");
        drawText(20, 126, 0.7f, app.busy() ? kTextDim : kPink, msg, 440, true);
        return;
    }

    const int rowCount = static_cast<int>(cond->filters.size());
    constexpr int kVisibleRows = 8;
    const int rowScroll = std::max(0, std::min(std::max(0, rowCount - kVisibleRows), ui.rowScroll));
    const auto selIt = ui.selections.find(activeType);

    for (int vis = 0; vis < std::min(kVisibleRows, rowCount - rowScroll); ++vis) {
        const int r = rowScroll + vis;
        const int ry = 42 + vis * 25;
        const bool focusedRow = (r == ui.rowIndex);
        const auto& group = cond->filters[static_cast<size_t>(r)];
        const size_t valCount = group.values.size();
        const size_t sel = (selIt != ui.selections.end() && static_cast<size_t>(r) < selIt->second.size() && valCount > 0)
            ? std::min(selIt->second[static_cast<size_t>(r)], valCount - 1) : 0;

        if (focusedRow) {
            // M2: the focused row takes the 12% focus layer; other styles keep their accent bar.
            if (mat) fillRect(12, ry, 452, 23, kMatFocus);
            else {
                fillRect(12, ry, 452, 23, kPanelRaised);
                fillRect(12, ry, 3, 23, kPink);
            }
        }
        drawText(18, ry + 5, 0.5f, focusedRow ? kPink : kTextDim, group.name, 40);

        if (valCount == 0) continue;

        // Compute a whole-chip sliding window centered around `sel` so chips are never clipped mid-glyph.
        constexpr int kStripLeft = 64;
        constexpr int kStripWidth = 390;
        auto chipWidth = [&](size_t idx) {
            return bitmapMeasure(group.values[idx].name, 12) + 12;
        };
        auto chipGap = [](size_t idx) { return idx == 0 ? 10 : 5; };

        size_t winStart = sel, winEnd = sel;
        int used = chipWidth(sel);
        for (;;) {
            bool grew = false;
            if (winStart > 0) {
                const int need = chipWidth(winStart - 1) + chipGap(winStart - 1);
                if (used + need <= kStripWidth) {
                    --winStart;
                    used += need;
                    grew = true;
                }
            }
            if (winEnd + 1 < valCount) {
                const int need = chipGap(winEnd) + chipWidth(winEnd + 1);
                if (used + need <= kStripWidth) {
                    ++winEnd;
                    used += need;
                    grew = true;
                }
            }
            if (!grew) break;
        }

        if (winStart > 0) drawText(56, ry + 5, 0.5f, focusedRow ? kPink : kTextDim, "‹", 8);
        if (winEnd + 1 < valCount) drawText(456, ry + 5, 0.5f, focusedRow ? kPink : kTextDim, "›", 8);

        int cx = kStripLeft;
        for (size_t k = winStart; k <= winEnd; ++k) {
            const int cw = chipWidth(k);
            const bool activeChip = (k == sel);
            if (activeChip && focusedRow) {
                if (mat) {
                    fillRounded(cx, ry + 3, cw, 19, 4, kMatShadow);
                    fillRounded(cx, ry + 2, cw, 19, 9, kPink);
                    drawText(cx + 6, ry + 5, 0.5f, kMatOnPrimary, group.values[k].name, cw - 6);
                } else {
                    fillRect(cx, ry + 2, cw, 19, kPink);
                    drawText(cx + 6, ry + 5, 0.5f, white, group.values[k].name, cw - 6);
                }
            } else if (activeChip) {
                if (mat) {
                    fillRounded(cx, ry + 2, cw, 19, 9, kMatPrimaryContainer);
                    drawText(cx + 6, ry + 5, 0.5f, kMatOnPrimaryContainer, group.values[k].name, cw - 6);
                } else {
                    blendRect(cx, ry + 2, cw, 19, kPink, 44);
                    drawText(cx + 6, ry + 5, 0.5f, kPink, group.values[k].name, cw - 6);
                }
            } else {
                drawText(cx + 6, ry + 5, 0.5f, focusedRow ? kText : kTextDim, group.values[k].name, cw - 6);
            }
            cx += cw + chipGap(k);
        }
    }

    if (rowCount > kVisibleRows) {
        const int trackY = 42, trackH = kVisibleRows * 25 - 2;
        fillRect(466, trackY, 2, trackH, kLine);
        const int thumbH = std::max(20, trackH * kVisibleRows / rowCount);
        const int maxScroll = rowCount - kVisibleRows;
        const int thumbY = trackY + (trackH - thumbH) * rowScroll / std::max(1, maxScroll);
        fillRect(466, thumbY, 2, thumbH, kPink);
    }
}
#endif

void drawPgcPosters(const pspapp::App& app) {
    const auto& page = app.browsePage();
#if BILI_EXTENDED_FEATURES
    const bool isIndex = page.request.kind == pspapp::BrowseKind::PgcIndex;
    const bool isTabFeed = page.request.kind == pspapp::BrowseKind::Bangumi ||
                           page.request.kind == pspapp::BrowseKind::Cinema;
    const uint32_t white = color(255, 255, 255);
#endif
    const bool followed = page.request.kind == pspapp::BrowseKind::FollowBangumi ||
                          page.request.kind == pspapp::BrowseKind::FollowCinema;
    const bool mat = app.preferences().shellLayout();

    // Header bar
    if (mat) drawMaterialAppBar(0, kWidth, 31, kMatAppBar);
#if BILI_EXTENDED_FEATURES
    const bool matLight = shellTheme == ShellTheme::Material && !app.preferences().darkTheme;
    const uint32_t appChipBg = matLight ? color(173, 20, 87)
        : (shellTheme == ShellTheme::Material ? kMatPrimaryContainer : kPanelRaised);
    const uint32_t appChipFg = matLight ? kMatOnAppBar
        : (shellTheme == ShellTheme::Material ? kMatOnPrimaryContainer : kText);
    if (isIndex) {
        const auto labels = app.pgcActiveLabels();
        int cx = 12;
        for (size_t i = 0; i < labels.size(); ++i) {
            const int cw = bitmapMeasure(labels[i], 12) + 12;
            if (i > 0 && cx + cw > 396) {
                const std::string more = "+" + std::to_string(labels.size() - i);
                const int mw = bitmapMeasure(more, 12) + 10;
                if (cx + mw <= 398) {
                    if (mat) {
                        fillRounded(cx, 6, mw, 19, shellRadius(4), appChipBg);
                        drawText(cx, 9, 0.5f, appChipFg, more, mw, true);
                    } else {
                        blendRect(cx, 6, mw, 20, kPink, 32);
                        drawText(cx, 10, 0.5f, kPink, more, mw, true);
                    }
                }
                break;
            }
            if (mat) {
                const uint32_t chipBg = i == 0 ? (matLight ? color(255, 255, 255) : kPink) : appChipBg;
                const uint32_t chipFg = i == 0 ? (matLight ? kPink : kMatOnPrimary) : appChipFg;
                fillRounded(cx, 6, cw, 19, shellRadius(4), chipBg);
                drawText(cx, 9, 0.5f, chipFg, labels[i], cw, true);
            } else if (i == 0) {
                fillRect(cx, 6, cw, 20, kPink);
                drawText(cx, 10, 0.5f, white, labels[i], cw, true);
            } else {
                blendRect(cx, 6, cw, 20, kPink, 44);
                drawText(cx, 10, 0.5f, kPink, labels[i], cw, true);
            }
            cx += cw + 6;
        }
        if (mat) {
            fillRounded(404, 6, 64, 19, shellRadius(4), appChipBg);
            drawText(404, 9, 0.5f, appChipFg, BTN_SQUARE " 筛选", 64, true);
        } else {
            blendRect(404, 6, 64, 20, kPink, 36);
            drawText(404, 10, 0.5f, kPink, BTN_SQUARE " 筛选", 64, true);
        }
    } else {
        drawText(12, mat ? 6 : 7, 0.9f, mat ? kMatOnAppBar : kPink, page.title, 360);
        if (isTabFeed) {
            if (mat) {
                fillRounded(404, 6, 64, 19, shellRadius(4), appChipBg);
                drawText(404, 9, 0.5f, appChipFg, BTN_SQUARE " 筛选", 64, true);
            } else {
                blendRect(404, 6, 64, 20, kPink, 36);
                drawText(404, 10, 0.5f, kPink, BTN_SQUARE " 筛选", 64, true);
            }
        }
    }
#else
    drawText(12, mat ? 6 : 7, 0.9f, mat ? kMatOnAppBar : kPink, page.title, 360);
#endif
    if (!mat) fillRect(12, 31, 456, 1, kLine);

    // Sub-header: module tabs for Bangumi/Cinema, result count for PgcIndex, label for Follow*
#if BILI_EXTENDED_FEATURES
    if (isTabFeed && !page.pgcModules.empty()) {
        const size_t activeMod = std::min(app.pgcModule(), page.pgcModules.size() - 1);
        constexpr int kTabLeft = 12;
        constexpr int kTabMaxWidth = 342;
        size_t firstTab = activeMod, lastTab = activeMod;
        int used = bitmapMeasure(page.pgcModules[activeMod].title, 12);
        for (;;) {
            bool grew = false;
            if (firstTab > 0) {
                const int need = bitmapMeasure(page.pgcModules[firstTab - 1].title, 12) + 14;
                if (used + need <= kTabMaxWidth) { --firstTab; used += need; grew = true; }
            }
            if (lastTab + 1 < page.pgcModules.size()) {
                const int need = bitmapMeasure(page.pgcModules[lastTab + 1].title, 12) + 14;
                if (used + need <= kTabMaxWidth) { ++lastTab; used += need; grew = true; }
            }
            if (!grew) break;
        }
        int tx = kTabLeft;
        for (size_t m = firstTab; m <= lastTab; ++m) {
            const std::string& label = page.pgcModules[m].title;
            const int w = bitmapMeasure(label, 12);
            const bool active = m == activeMod;
            drawText(tx, 38, 0.5f, active ? kPink : kTextDim, label, w + 4);
            if (active) fillRect(tx, 53, w, 2, kPink);
            tx += w + 14;
        }
    } else if (isIndex) {
        const std::string summary = page.totalCount > 0
            ? ("共 " + std::to_string(page.totalCount) + " 部")
            : (app.busy() ? "正在载入…" : "筛选结果");
        drawText(12, 38, 0.5f, kTextDim, summary, 220);
    } else {
#endif
        drawText(12, 38, 0.5f, kPink, followed ? "已追作品" : "推荐", 140);
        fillRect(12, 53, followed ? 48 : 24, mat ? 2 : 1, kPink);
#if BILI_EXTENDED_FEATURES
    }
#endif

    const size_t first = app.browseSelection() / 4 * 4;

    if (app.browseError()) {
        drawText(12, 105, 0.7f, kPink,
                 pspapp::errorMessage(app.browseError()) + " · " BTN_TRIANGLE " 重试", 456);
        if (app.browseError().kind == pspapp::ErrorKind::LoginRequired ||
            app.browseError().kind == pspapp::ErrorKind::SessionExpired) {
            drawText(12, 130, 0.7f, kTextDim,
                     std::string(app.preferences().confirmButton()) + " 登录 / " BTN_TRIANGLE " 重试", 456);
        }
    } else if (page.items.empty()) {
#if BILI_EXTENDED_FEATURES
        const std::string emptyMsg = app.busy() ? "正在载入…"
            : isIndex ? ("暂无符合条件的作品 · 按 " BTN_SQUARE " 调整筛选") : "暂无内容";
#else
        const std::string emptyMsg = app.busy() ? "正在载入…" : "暂无内容";
#endif
        drawText(12, 105, 0.7f, kTextDim, emptyMsg, 456);
    } else {
        for (size_t i = first; i < std::min(first + 4, page.items.size()); ++i) {
            const auto& item = page.items[i];
            const int x = 12 + static_cast<int>(i - first) * 118;
            const bool selected = i == app.browseSelection();
            if (mat) drawMaterialCard(x - 4, 58, 108, 186, 4, selected);
            if (item.next.kind != pspapp::BrowseKind::Season) {
                fillRect(x, 62, 100, 134, kPanelRaised);
                blendRect(x, 62, 100, 134, kPink, selected ? 44 : 20);
                drawText(x + 4, 112, 0.7f, kPink, item.title, 92, true);
                drawText(x + 4, 136, 0.5f, kTextDim, "››", 92, true);
            } else {
                drawCover(pspapp::pgcCoverKey(item), x, 62, 100, 134);
            }
            if (selected && !mat) {
                fillRect(x - 2, 60, 104, 2, kBlue);
                fillRect(x - 2, 196, 104, 2, kBlue);
                fillRect(x - 2, 60, 2, 138, kBlue);
                fillRect(x + 100, 60, 2, 138, kBlue);
            }
            drawWrapped(x, 200, 0.7f, selected ? kPink : kText, item.title, 100, 2, 16);
            drawText(x, 232, 0.5f, kTextDim, item.subtitle, 100);
        }
    }

#if BILI_EXTENDED_FEATURES
    if (app.pgcFilterOpen()) drawPgcFilterOverlay(app);
#endif
}

void drawPgcEpisodes(const pspapp::App& app) {
    const auto& page = app.browsePage();
    const bool mat = app.preferences().shellLayout();
    std::vector<size_t> episodes;
    for (size_t i = 0; i < page.items.size(); ++i)
        if (page.items[i].next.kind == pspapp::BrowseKind::Episode) episodes.push_back(i);
    const size_t totalEpisodes = page.totalEpisodes ? page.totalEpisodes : episodes.size();
    const bool synopsis = app.browseSelection() < page.items.size() &&
                          page.items[app.browseSelection()].next.kind == pspapp::BrowseKind::Text;
    if (mat) {
        drawMaterialAppBar(0, kWidth, 44, kMatAppBar);
        drawText(12, 5, 0.9f, kMatOnAppBar, page.title, 370);
        const bool matLight = shellTheme == ShellTheme::Material && !app.preferences().darkTheme;
        fillRounded(404, 6, 64, 19, shellRadius(4), page.followed
            ? (matLight ? color(173, 20, 87) : (shellTheme == ShellTheme::Material ? kMatPrimaryContainer : kPanelRaised))
            : (matLight ? color(255, 255, 255) : kPink));
        drawText(404, 9, 0.5f, page.followed
            ? (matLight ? kMatOnAppBar : (shellTheme == ShellTheme::Material ? kMatOnPrimaryContainer : kText))
            : (matLight ? kPink : kMatOnPrimary),
            page.followed ? "已追番" : "+ 追番", 64, true);
        drawText(12, 26, 0.5f, kMatAppBarDim, page.subtitle.empty()
            ? "共" + std::to_string(totalEpisodes) + "集" : page.subtitle, 456);
    } else {
        drawText(12, 6, 0.9f, kText, page.title, 370);
        drawText(408, 10, 0.5f, kPink, page.followed ? "已追番" : "+ 追番", 60);
        drawText(12, 27, 0.5f, kTextDim, page.subtitle.empty()
            ? "共" + std::to_string(totalEpisodes) + "集" : page.subtitle, 456);
        fillRect(12, 43, 456, 1, kLine);
    }
    drawText(12, 48, 0.5f, synopsis ? kTextDim : kPink, "分集", 36);
    drawText(60, 48, 0.5f, synopsis ? kPink : kTextDim, "简介", 36);
    fillRect(synopsis ? 60 : 12, 62, 24, mat ? 2 : 1, kPink);
    if (synopsis) {
        if (mat) drawMaterialCard(12, 70, 456, 173, 4, false);
        drawWrapped(mat ? 22 : 12, 76, 0.7f, kText, page.description, mat ? 436 : 456, 8, bodySize + 4);
        return;
    }
    const auto selected = std::find(episodes.begin(), episodes.end(), app.browseSelection());
    const size_t ordinal = selected == episodes.end() ? 0 : static_cast<size_t>(selected - episodes.begin());
    const size_t first = ordinal / 3 * 3;
    if (episodes.empty()) drawText(12, 92, 0.7f, kTextDim, "暂无分集", 456);
    for (size_t n = first; n < std::min(first + 3, episodes.size()); ++n) {
        const auto& item = page.items[episodes[n]];
        const int y = 70 + static_cast<int>(n - first) * 58;
        const bool active = episodes[n] == app.browseSelection();
        if (mat) {
            drawMaterialCard(10, y - 3, 460, 54, 4, active);
        } else if (active) {
            fillRect(8, y - 3, 464, 56, kPanelRaised);
        }
        drawCover(item.bvid.empty() ? pspapp::pgcCoverKey(item) : item.bvid, mat ? 16 : 12, y, 92, 48);
        if (active && !mat) {
            fillRect(10, y - 2, 96, 2, kBlue);
            fillRect(10, y + 50, 96, 2, kBlue);
            fillRect(10, y - 2, 2, 54, kBlue);
            fillRect(104, y - 2, 2, 54, kBlue);
        }
        drawText(118, y + 5, 0.7f, active ? kPink : kText, item.title, 344);
        std::string status;
        if (item.completed) status = "已看完";
        else if (item.startMs > 0) status = "继续观看 · " + formatDuration(static_cast<int>(item.startMs / 1000)) + " / " + formatDuration(item.duration);
        else if (item.duration > 0) status = std::to_string(item.duration / 60) + "分钟";
        if (!item.subtitle.empty()) status += (status.empty() ? "" : " · ") + item.subtitle;
        drawText(118, y + 29, 0.5f, kTextDim, status, 344);
    }
}

void fillRectClipped(int x, int y, int w, int h, uint32_t shade, int clipTop, int clipBottom) {
    if (w <= 0 || h <= 0) return;
    const int top = std::max(y, clipTop), bottom = std::min(y + h, clipBottom);
    if (bottom > top) fillRect(x, top, w, bottom - top, shade);
}

void drawThemedCardClipped(const pspapp::App& app, int x, int y, int w, int h, bool selected, float lift,
                           int clipTop, int clipBottom) {
    if (y >= clipBottom || y + h <= clipTop) return;
    const bool mat = app.preferences().shellLayout();
    const bool tile = app.preferences().tileHome();
    const bool metro = app.preferences().metro();
    if (mat) {
        drawMaterialCardLift(x, y, w, h, 4, lift, clipTop, clipBottom);
        return;
    }
    if (tile && metro) {
        fillRectClipped(x, y, w, h, selected ? kPanelRaised : kPanel, clipTop, clipBottom);
        drawOutlineClipped(x, y, w, h, 1, kLine, clipTop, clipBottom);
        if (selected) fillRectClipped(x, y, 3, h, kPink, clipTop, clipBottom);
        return;
    }
    if (tile) {
        fillRectClipped(x, y, w, h, selected ? kTilePalette[0] : kPanelRaised, clipTop, clipBottom);
        return;
    }
    fillRectClipped(x, y, w, h, selected ? kPanelRaised : kPanel, clipTop, clipBottom);
    drawOutlineClipped(x, y, w, h, 1, kLine, clipTop, clipBottom);
    if (selected) fillRectClipped(x, y, 3, h, kPink, clipTop, clipBottom);
}

void drawDynamicFeed(const pspapp::App& app) {
    const auto& page = app.browsePage();
    const bool mat = app.preferences().shellLayout();
    const bool tile = app.preferences().tileHome();
    const bool metro = app.preferences().metro();
    const bool hasRail = !page.upList.empty();
    const size_t upSel = hasRail ? std::min(app.dynamicUpSelection(), page.upList.size() - 1) : 0;
    const bool upFocus = hasRail && app.dynamicUpFocus();
    const std::string activeUpLabel = hasRail ? page.upList[upSel].title : page.title;

    const std::string headerTitle = hasRail ? "动态" : page.title;

    // Header bar (y=0..28)
    if (mat) {
        drawMaterialAppBar(0, kWidth, 28, kMatAppBar);
        drawText(12, 5, 0.9f, kMatOnAppBar, headerTitle, hasRail ? 52 : 340);
        if (hasRail) {
            const int chipW = std::min(240, bitmapMeasure(activeUpLabel, 12) + 14);
            const uint32_t chipBg = (shellTheme == ShellTheme::Material && !app.preferences().darkTheme)
                ? color(173, 20, 87) : kMatPrimaryContainer;
            const uint32_t chipFg = (shellTheme == ShellTheme::Material && !app.preferences().darkTheme)
                ? kMatOnAppBar : kMatOnPrimaryContainer;
            fillRounded(66, 5, chipW, 18, shellRadius(4), chipBg);
            drawText(73, 7, 0.5f, chipFg, activeUpLabel, chipW - 14);
        }
    } else {
        drawText(12, 3, 0.9f, kText, headerTitle, hasRail ? 52 : 340);
        if (hasRail) drawText(66, 7, 0.5f, kPink, activeUpLabel, 260);
        fillRect(12, 27, 456, 1, kLine);
    }

    // Left UP Creator Rail (Wiliwili style)
    if (hasRail) {
        constexpr int railX = 0, railW = 108, railTop = 29, railBottom = 247;
        const uint32_t railBg = mat ? kMatRailBg : kPanel;
        const uint32_t railLine = (mat && shellTheme == ShellTheme::Aero) ? kMatOutline : kLine;
        fillRect(railX, railTop, railW, railBottom - railTop, railBg);
        fillRect(railW, railTop, 1, railBottom - railTop, railLine);

        constexpr size_t kVisibleUps = 8;
        const size_t maxFirst = page.upList.size() > kVisibleUps ? page.upList.size() - kVisibleUps : 0;
        const size_t upFirst = upSel >= kVisibleUps - 2 ? std::min(upSel - (kVisibleUps - 2), maxFirst) : 0;
        for (size_t i = upFirst; i < std::min(upFirst + kVisibleUps, page.upList.size()); ++i) {
            const auto& up = page.upList[i];
            const int ry = 33 + static_cast<int>(i - upFirst) * 26;
            const bool active = i == upSel;
            if (active && upFocus) {
                if (mat) {
                    fillRounded(4, ry, railW - 8, 23, shellRadius(4), kMatFocus);
                    drawOutlineClipped(4, ry, railW - 8, 23, 1,
                                       kMatFocusRing, railTop, railBottom);
                } else if (tile && !metro) {
                    fillRect(4, ry, railW - 8, 23, kTilePalette[0]);
                } else {
                    fillRect(4, ry, railW - 8, 23, kPanelRaised);
                    fillRect(4, ry, 3, 23, kPink);
                }
            } else if (active) {
                if (mat) {
                    fillRounded(4, ry, railW - 8, 23, shellRadius(4), kMatPrimaryContainer);
                } else {
                    fillRect(4, ry, railW - 8, 23, kPanelRaised);
                }
                fillRect(4, ry + 3, 2, 17, kPink);
            }
            const uint32_t avatarColor = i == 0 ? kPink : avatarShade(up.title);
            drawDisc(15, ry + 11, 7, avatarColor, railTop, railBottom);
            if (up.duration != 0)
                drawDisc(20, ry + 5, 2, kPink, railTop, railBottom);
            const uint32_t nameInk = (active && tile && !metro && upFocus) ? color(255, 255, 255)
                                   : active ? kPink : kText;
            drawText(26, ry + 5, 0.48f, nameInk, up.title, railW - 32, false, railTop, railBottom);
        }
    }

    // Right Dynamic Feed Stream
    const int feedX = hasRail ? 114 : 12;
    const int feedW = hasRail ? 356 : 456;
    constexpr int clipTop = 30, clipBottom = 246;

    if (app.browseError()) {
        drawText(feedX + 4, 86, 0.68f, kPink,
                 pspapp::errorMessage(app.browseError()) + " · " BTN_TRIANGLE " 重试", feedW - 8);
        if (app.browseError().kind == pspapp::ErrorKind::LoginRequired ||
            app.browseError().kind == pspapp::ErrorKind::SessionExpired) {
            drawText(feedX + 4, 112, 0.56f, kTextDim,
                     std::string(app.preferences().confirmButton()) + " 登录 / " BTN_TRIANGLE " 重试", feedW - 8);
        }
        return;
    }
    if (page.items.empty()) {
        drawText(feedX + 4, 96, 0.68f, kTextDim, app.busy() ? "正在载入…" : "暂无动态", feedW - 8);
        return;
    }

    struct DynCardLayout {
        int y, h, capLines, quoteLines;
        bool hasMedia, hasQuote;
    };
    const int bodyH = fontSize(0.7f) + 3;
    std::vector<DynCardLayout> boxes;
    std::vector<int> itemTops;
    boxes.reserve(page.items.size());
    itemTops.reserve(page.items.size());
    int totalH = 4;
    for (const auto& item : page.items) {
        const std::string coverKey = item.bvid.empty() ? item.coverKey : item.bvid;
        const bool hasMedia = !item.picture.empty() && !coverKey.empty();
        const bool hasQuote = !hasMedia && !item.forwardText.empty();
        const int capLines = item.text.empty() ? 0
            : std::min(2, static_cast<int>(textLines(item.text, fontSize(0.7f), feedW - 20).size()));
        const int quoteLines = hasQuote
            ? std::min(2, static_cast<int>(textLines(item.forwardText, fontSize(0.5f), feedW - 30).size()))
            : 0;
        int h = 24;
        if (capLines > 0) h += capLines * bodyH + 4;
        if (hasMedia) h += 60;
        else if (hasQuote) h += 18 + quoteLines * 14 + 4;
        h += 18;
        h = std::max(64, h);
        itemTops.push_back(totalH);
        boxes.push_back({totalH, h, capLines, quoteLines, hasMedia, hasQuote});
        totalH += h + 6;
    }

    syncVariableWindow(app, itemTops);
    const size_t sel = std::min(app.browseSelection(), boxes.size() - 1);
    const int viewH = clipBottom - clipTop;
    const int maxScroll = std::max(0, totalH - viewH);
    const int rawTarget = std::max(0, boxes[sel].y - 10);
    const int scroll = updateScroll(static_cast<float>(std::min(rawTarget, maxScroll)));
    const int focusedIdx = upFocus ? -1 : static_cast<int>(sel);
    const uint32_t white = color(255, 255, 255);

    for (size_t i = 0; i < page.items.size(); ++i) {
        const auto& box = boxes[i];
        const int cy = clipTop + box.y - scroll;
        if (cy + box.h <= clipTop || cy >= clipBottom) continue;

        const auto& item = page.items[i];
        const bool selected = static_cast<int>(i) == focusedIdx;
        const bool tileFocus = tile && !metro && selected;
        const float lift = mat ? materialLift(static_cast<int>(i), focusedIdx) : (selected ? 1.f : 0.f);
        drawThemedCardClipped(app, feedX, cy, feedW, box.h, selected, lift, clipTop, clipBottom);

        const uint32_t titleInk = tileFocus ? white : (selected ? kPink : kText);
        const uint32_t bodyInk = tileFocus ? white : kText;
        const uint32_t dimInk = tileFocus ? color(222, 230, 252) : kTextDim;

        // Author header + type badge chip
        int py = cy + 6;
        drawDisc(feedX + 14, py + 7, 6, avatarShade(item.title), clipTop, clipBottom);
        const std::string badgeText = item.badge.empty() ? "动态" : item.badge;
        const int badgeW = std::min(86, bitmapMeasure(badgeText, 12) + 12);
        const int badgeX = feedX + feedW - badgeW - 8;
        const int nameMaxW = std::max(40, badgeX - (feedX + 26) - 6);
        const int nameW = std::min(nameMaxW, bitmapMeasure(item.title, 12));
        drawText(feedX + 25, py, 0.5f, titleInk, item.title, nameW + 2, false, clipTop, clipBottom);
        const int timeX = feedX + 25 + nameW + 8;
        if (!item.subtitle.empty() && timeX + 28 < badgeX)
            drawText(timeX, py, 0.45f, dimInk, item.subtitle, badgeX - timeX - 4, false, clipTop, clipBottom);

        const uint32_t chipBg = mat ? kMatPrimaryContainer : (tileFocus ? color(255, 255, 255, 40) : kPanelRaised);
        const uint32_t chipFg = mat ? kMatOnPrimaryContainer : (tileFocus ? white : kPink);
        fillRoundedClipped(badgeX, py, badgeW, 14, shellRadius(3), chipBg, clipTop, clipBottom);
        drawText(badgeX, py + 1, 0.42f, chipFg, badgeText, badgeW, true, clipTop, clipBottom);
        py += 18;

        // Main caption
        if (box.capLines > 0) {
            drawWrapped(feedX + 10, py, 0.7f, bodyInk, item.text, feedW - 20, box.capLines, bodyH, clipTop, clipBottom);
            py += box.capLines * bodyH + 4;
        }

        // Embedded media card (Video / Draw / Live) or Repost quote box
        if (box.hasMedia) {
            const std::string coverKey = item.bvid.empty() ? item.coverKey : item.bvid;
            const uint32_t boxBg = tileFocus ? color(0, 0, 0, 48) : kPanelRaised;
            fillRoundedClipped(feedX + 10, py, feedW - 20, 56, shellRadius(3), boxBg, clipTop, clipBottom);
            drawOutlineClipped(feedX + 10, py, feedW - 20, 56, 1, kLine, clipTop, clipBottom);
            drawCover(coverKey, feedX + 13, py + 3, 88, 50, false, clipTop, clipBottom);
            if (item.duration > 0) {
                const std::string dur = formatDuration(item.duration);
                const int durW = static_cast<int>(dur.size()) * 6 + 6;
                fillRoundedClipped(feedX + 13 + 88 - durW - 2, py + 3 + 50 - 13, durW, 12, shellRadius(2),
                                   color(0, 0, 0, 195), clipTop, clipBottom);
                drawText(feedX + 13 + 88 - durW + 1, py + 3 + 50 - 13, 0.4f, white, dur, durW - 2,
                         false, clipTop, clipBottom);
            }
            const int infoX = feedX + 108;
            const int infoW = feedW - 122;
            const std::string mediaTitle = item.forwardText.empty() ? badgeText : item.forwardText;
            drawWrapped(infoX, py + 5, 0.5f, bodyInk, mediaTitle, infoW, 2, 16, clipTop, clipBottom);
            if (!item.forwardAuthor.empty() && item.forwardAuthor != mediaTitle)
                drawText(infoX, py + 38, 0.44f, dimInk, item.forwardAuthor, infoW, false, clipTop, clipBottom);
            else if (!item.subtitle.empty())
                drawText(infoX, py + 38, 0.44f, dimInk, item.subtitle, infoW, false, clipTop, clipBottom);
        } else if (box.hasQuote) {
            const int qH = 16 + box.quoteLines * 14;
            fillRectClipped(feedX + 10, py, feedW - 20, qH, kPanelRaised, clipTop, clipBottom);
            fillRectClipped(feedX + 10, py, 2, qH, kPink, clipTop, clipBottom);
            drawText(feedX + 16, py + 2, 0.45f, kPink,
                     item.forwardAuthor.empty() ? "原动态" : ("@" + item.forwardAuthor), feedW - 30,
                     false, clipTop, clipBottom);
            drawWrapped(feedX + 16, py + 16, 0.5f, dimInk, item.forwardText, feedW - 30, box.quoteLines, 14,
                        clipTop, clipBottom);
        }

        // Bottom engagement bar
        if (!item.statLine.empty())
            drawText(feedX + 10, cy + box.h - 15, 0.44f, dimInk, item.statLine, feedW - 20,
                     false, clipTop, clipBottom);
    }
}

void drawDynamicDetail(const pspapp::App& app) {
    const auto& page = app.browsePage();
    const bool mat = app.preferences().shellLayout();
    const bool tile = app.preferences().tileHome();
    const bool metro = app.preferences().metro();

    // App bar (y=0..42)
    if (mat) {
        drawMaterialAppBar(0, kWidth, 42, kMatAppBar);
        drawText(12, 4, 0.9f, kMatOnAppBar, page.title, 360);
        const bool matLight = shellTheme == ShellTheme::Material && !app.preferences().darkTheme;
        fillRounded(404, 6, 64, 19, shellRadius(4), page.followed
            ? (matLight ? color(173, 20, 87) : (shellTheme == ShellTheme::Material ? kMatPrimaryContainer : kPanelRaised))
            : (matLight ? color(255, 255, 255) : kPink));
        drawText(404, 9, 0.5f, page.followed
            ? (matLight ? kMatOnAppBar : (shellTheme == ShellTheme::Material ? kMatOnPrimaryContainer : kText))
            : (matLight ? kPink : kMatOnPrimary),
            page.followed ? "已赞" : "+ 赞", 64, true);
        drawText(12, 24, 0.48f, kMatAppBarDim, page.subtitle.empty() ? "动态详情" : page.subtitle, 456);
    } else {
        drawText(12, 4, 0.9f, kText, page.title, 360);
        drawText(408, 8, 0.5f, kPink, page.followed ? "已赞" : "+ 赞", 60);
        drawText(12, 25, 0.48f, kTextDim, page.subtitle.empty() ? "动态详情" : page.subtitle, 456);
        fillRect(12, 41, 456, 1, kLine);
    }

    if (app.browseError()) {
        drawText(12, 74, 0.7f, kPink, pspapp::errorMessage(app.browseError()) + " · " BTN_TRIANGLE " 重试", 456);
        return;
    }

    // Post summary card
    const int descLines = page.description.empty() ? 0 : 2;
    const int summaryH = descLines ? 54 : 24;
    if (mat) drawMaterialCard(12, 46, 456, summaryH, 4, false);
    else {
        fillRect(12, 46, 456, summaryH, kPanel);
        drawOutlineClipped(12, 46, 456, summaryH, 1, kLine, 46, 246);
    }
    if (descLines)
        drawWrapped(20, 50, 0.54f, kText, page.description, 440, 2, 16, 46, 46 + summaryH);
    if (!page.nextAux.empty())
        drawText(20, 46 + summaryH - 16, 0.45f, kTextDim, page.nextAux, 440);

    const int clipTop = 46 + summaryH + 6;
    constexpr int clipBottom = 246;
    if (page.items.empty()) {
        drawText(12, clipTop + 20, 0.7f, kTextDim, app.busy() ? "正在载入…" : "暂无内容", 456);
        return;
    }

    struct DetailBox { int y, h; bool hasMedia; };
    std::vector<DetailBox> boxes;
    boxes.reserve(page.items.size());
    int totalH = 2;
    for (const auto& item : page.items) {
        const std::string key = item.bvid.empty() ? item.coverKey : item.bvid;
        const bool hasMedia = !item.picture.empty() && !key.empty();
        const int h = hasMedia ? 58 : 36;
        boxes.push_back({totalH, h, hasMedia});
        totalH += h + 6;
    }

    const size_t sel = std::min(app.browseSelection(), boxes.size() - 1);
    const int maxScroll = std::max(0, totalH - (clipBottom - clipTop));
    const int scroll = updateScroll(static_cast<float>(std::min(std::max(0, boxes[sel].y - 8), maxScroll)));
    const uint32_t white = color(255, 255, 255);

    for (size_t i = 0; i < page.items.size(); ++i) {
        const auto& box = boxes[i];
        const int cy = clipTop + box.y - scroll;
        if (cy + box.h <= clipTop || cy >= clipBottom) continue;
        const auto& item = page.items[i];
        const bool selected = i == sel;
        const bool tileFocus = tile && !metro && selected;
        const float lift = mat ? materialLift(static_cast<int>(i), static_cast<int>(sel)) : (selected ? 1.f : 0.f);
        drawThemedCardClipped(app, 12, cy, 456, box.h, selected, lift, clipTop, clipBottom);

        const uint32_t titleInk = tileFocus ? white : (selected ? kPink : kText);
        const uint32_t dimInk = tileFocus ? color(222, 230, 252) : kTextDim;
        if (box.hasMedia) {
            const std::string key = item.bvid.empty() ? item.coverKey : item.bvid;
            drawCover(key, 18, cy + 4, 88, 50, false, clipTop, clipBottom);
            drawWrapped(114, cy + 6, 0.7f, titleInk, item.title, 344, 1, 18, clipTop, clipBottom);
            const std::string sub = !item.subtitle.empty() ? item.subtitle
                : (item.duration > 0 ? formatDuration(item.duration) : "点击打开");
            drawText(114, cy + 30, 0.5f, dimInk, sub, 344, false, clipTop, clipBottom);
        } else {
            const char* tag = item.next.kind == pspapp::BrowseKind::Text ? "全文"
                : item.next.kind == pspapp::BrowseKind::Space ? "UP主"
                : item.next.kind == pspapp::BrowseKind::Comments ? "评论"
                : item.next.kind == pspapp::BrowseKind::DynamicDetail ? "原帖" : "操作";
            fillRoundedClipped(20, cy + 9, 42, 18, shellRadius(3),
                               mat ? kMatPrimaryContainer : kPanelRaised, clipTop, clipBottom);
            drawText(20, cy + 11, 0.45f, mat ? kMatOnPrimaryContainer : kPink, tag, 42, true, clipTop, clipBottom);
            drawText(70, cy + 9, 0.68f, titleInk, item.title, 388, false, clipTop, clipBottom);
        }
    }
}

void drawBrowse(const pspapp::App& app) {
    if (app.commentPage()) { drawCommentList(app); return; }
    const auto& page = app.browsePage();
    if (page.request.kind == pspapp::BrowseKind::DynamicFeed) { drawDynamicFeed(app); return; }
    if (page.request.kind == pspapp::BrowseKind::DynamicDetail) { drawDynamicDetail(app); return; }
    if (pspapp::isPgcPosterPage(page.request.kind)) { drawPgcPosters(app); return; }
    const bool mat = app.preferences().shellLayout();
    if (!app.browseError() && !page.items.empty()) {
        if (page.request.kind == pspapp::BrowseKind::Season) { drawPgcEpisodes(app); return; }
        if (pspapp::isVideoListPage(page)) {
            if (mat) drawBrowseVideosMaterial(app);
            else if (app.preferences().metro()) drawBrowseVideosMetro(app);
            else if (app.preferences().tileHome()) drawBrowseVideosTiles(app);
            else drawBrowseVideosClassic(app);
            return;
        }
    }
    if (page.request.kind == pspapp::BrowseKind::VideoCollection ||
        page.request.kind == pspapp::BrowseKind::VideoActions) {
        drawDetailTabs(app, 0);
    } else if (mat) {
        drawMaterialAppBar(0, kWidth, 28, kMatAppBar);
        drawText(12, 5, 0.9f, kMatOnAppBar, page.title, 456);
    } else {
        drawText(12, 3, 0.9f, kText, page.title, 456);
        fillRect(12, 26, 456, 1, kLine);
    }
    if (page.request.kind == pspapp::BrowseKind::Image) {
        const unsigned gen = app.coverGeneration();
        if (imageKey != page.description || (!imageTexture.buffer.data && imageGeneration != gen)) {
            imageKey = page.description;
            imageGeneration = gen;
            geBarrier();  // sprites queued with the previous texture must finish before it is freed
            imageTexture = CoverTexture{};
            imageWidth = imageHeight = 0;
            CoverTexture decoded;
            if (decodeCoverKey(imageKey, 0, 0, decoded, &imageWidth, &imageHeight)) {
                sceKernelDcacheWritebackRange(decoded.buffer.data, static_cast<unsigned>(decoded.buffer.bytes));
                imageTexture = std::move(decoded);
            }
        }
        if (!imageTexture.buffer.data)
            drawText(12, 90, 0.7f, kTextDim,
                     "图片加载失败 · " + std::string(app.preferences().backButton()) + " 返回动态", 456);
        else {
            const int x = (480 - imageWidth) / 2, y = 32 + (214 - imageHeight) / 2;
            geSprite(TexState{TexKind::Color5650, imageTexture.buffer.data, imageTexture.texWidth, imageTexture.texHeight}, x, y,
                     imageWidth, imageHeight, 0, 0, 0xffffffffu, 0, 30, kWidth, 246);
        }
        return;
    }
    if (page.request.kind == pspapp::BrowseKind::Text) {
        const auto lines = textLines(page.description, app.preferences().bodySize, 456);
        const int height = app.preferences().bodySize + 4;
        for (size_t i = 0; i < lines.size(); ++i) {
            const int y = 34 + static_cast<int>(i) * height - app.browseScroll();
            if (y >= 246) break;
            if (y + height > 32) drawText(12, y, 0.7f, kText, lines[i], 456, false, 32, 246);
        }
        return;
    }
    int top = 35;
    if (app.browseError()) {
        drawText(12, top, 0.5f, kPink, pspapp::errorMessage(app.browseError()) + " · " BTN_TRIANGLE " 重试", 456);
        top += 20;
    } else if (!page.description.empty()) {
        drawWrapped(12, top, 0.5f, kTextDim, page.description, 456, 2, 16);
        top += 38;
    }
    if (page.items.empty()) {
        drawText(12, top + 27, 0.7f, kTextDim, app.busy() ? "正在载入…" :
            app.browseError() ? std::string(app.preferences().confirmButton()) + " 登录 / " BTN_TRIANGLE " 重试" : "暂无内容", 456);
        return;
    }
    syncFixedWindow(app, 1, 0);
    const size_t total = page.items.size();
    const size_t first = app.browseSelection() > 1 ? app.browseSelection() - 1 : 0;
    for (size_t index = first; index < total; ++index) {
        const int y = top + static_cast<int>(index - first) * 68;
        if (y + 30 > 246) break;
        const bool selected = index == app.browseSelection();
        const bool tile = app.preferences().tileHome();
        // Tile theme: each row is a tile; Material 2: each row is an elevated 4dp card.
        const int inset = (tile || mat) ? 10 : 0, width = (tile || mat) ? 436 : 456;
        const uint32_t white = color(255, 255, 255);
        const bool metro = app.preferences().metro();
        const uint32_t titleShade = tile ? (metro || !selected ? kText : white) : (selected ? kPink : kText);
        const uint32_t noteShade = tile && !metro && selected ? color(222, 230, 252) : kTextDim;
        if (mat) drawMaterialCard(12, y, 456, 60, 4, selected);
        else if (tile && metro) { if (selected) drawSelection(12, y, 456, 62, 0, kHeight); }
        else if (tile) fillRect(12, y, 456, 62, selected ? kTilePalette[0] : kPanelRaised);
        else if (selected) fillRect(6, y + 2, 2, 50, kPink);

        const auto& item = page.items[index];
        drawWrapped(12 + inset, y + (tile || mat ? 6 : 0), 0.7f, titleShade, item.title, width, 1, 18);
        drawWrapped(12 + inset, y + (tile || mat ? 26 : 20), 0.5f, noteShade,
            item.next.kind == pspapp::BrowseKind::LiveStream || item.text.empty()
                ? item.subtitle : item.text, width, 2, 16);
        if (!tile && !mat && y + 62 < 246) fillRect(12, y + 62, 456, 1, kLine);
    }
}

}  // namespace

void ui_scroll_browse(pspapp::App& app, int direction) {
    if (app.browsePage().request.kind == pspapp::BrowseKind::Text) {
        const int height = app.preferences().bodySize + 4;
        app.setBrowseScrollLimit(std::max(0, static_cast<int>(textLines(app.browsePage().description, app.preferences().bodySize, 456).size()) * height - 215));
    }
    app.browseMove(0, direction);
}
void ui_comment_move(pspapp::App& app, int direction) {
    if (!app.commentPage()) return;
    if (app.commentExpanded()) {
        // A long expanded comment scrolls inside its row before the selection moves on.
        const CommentLayoutInfo& info = cachedComments(app, commentGeom(app)).info;
        const int inner = app.commentInner();
        if (direction > 0 && inner < info.layout.maxInner) { app.commentSetInner(std::min(info.layout.maxInner, inner + 2)); return; }
        if (direction < 0 && inner > 0) { app.commentSetInner(std::max(0, inner - 2)); return; }
    }
    app.commentMoveSelection(direction);
}

void ui_scroll_document(pspapp::App& app, int direction) {
    const int height = app.preferences().bodySize + 4;
    app.setDocumentScrollLimit(std::max(0, static_cast<int>(licenseLines(app).size()) * height - 198));
    app.moveSelection(0, direction);
}

int ui_tv_out_mode() { return uiTvMode; }
bool ui_tv_aspect_43() { return uiTvAspect43; }

void ui_restore_lcd() {
#if BILI_EXTENDED_FEATURES
    if (uiTvMode != WILI_TV_OUT_OFF) {
        const int rc = wiliSysSetTvOut(WILI_TV_OUT_OFF);
        sceDisplaySetMode(0, 480, 272);
        sceDisplayWaitVblankStart();
        WLOG_I(WLC_CLIENT, "TV-out restored to LCD (rc=%d)", rc);
        uiTvMode = WILI_TV_OUT_OFF;
        draw_buffer = nullptr;
    }
#endif
}

void ui_sync_tv_out() {
#if BILI_EXTENDED_FEATURES
    lastTvPollUs = sceKernelGetSystemTimeWide();
    const int cable = wiliSysCheckTvCable();
    int targetMode = WILI_TV_OUT_OFF;
    bool aspect43 = false;
    if (cable == WILI_TV_CABLE_COMPOSITE || cable == WILI_TV_CABLE_COMPONENT) {
        bool interlace = false;
        querySystemDisplaySettings(aspect43, interlace);
        targetMode = (cable == WILI_TV_CABLE_COMPOSITE)
            ? WILI_TV_OUT_COMPOSITE_INTERLACED
            : (interlace ? WILI_TV_OUT_COMPONENT_INTERLACED
                         : WILI_TV_OUT_COMPONENT_PROGRESSIVE);
    }
    uiTvAspect43 = aspect43;
    if (targetMode == uiTvMode) return;
    if (targetMode == WILI_TV_OUT_OFF) {
        ui_restore_lcd();
        configureUiDisplay();
        return;
    }
    const int rc = wiliSysSetTvOut(targetMode);
    if (rc >= 0) {
        uiTvMode = targetMode;
        WLOG_I(WLC_CLIENT, "TV-out active: cable=%d mode=%d (%s %s)",
               cable, uiTvMode,
               uiTvMode == WILI_TV_OUT_COMPONENT_PROGRESSIVE ? "720x480p" : "720x480i",
               uiTvAspect43 ? "4:3" : "16:9");
        configureUiDisplay();
    } else {
        WLOG_W(WLC_CLIENT, "TV cable=%d detected but DVE init failed (%d); keeping LCD",
               cable, rc);
    }
#endif
}

void ui_poll_tv_out() {
#if BILI_EXTENDED_FEATURES
    const uint64_t now = sceKernelGetSystemTimeWide();
    if (now - lastTvPollUs < 1000000u) return;
    ui_sync_tv_out();
#endif
}

void ui_init() {
    sceGuInit();
    draw_buffer = nullptr;
    configureUiDisplay();
    ui_sync_tv_out();
    bitmapFontInit("wqy.bmf");
    bitmapPrewarmAscii();
    titleFontInit("title.bmf");
    lyricFontInit("lyrics.bmf");
}

void ui_startup_status(const char *message) {
    beginFrame();
    fillRect(0, 0, kWidth, kHeight, kBackground);
    drawText(12, 12, 0.8f, kText, "WiliMini", 456);
    fillRect(0, 247, kWidth, kHeight - 247, kPanel);
    fillRect(0, 247, kWidth, 1, kLine);
    drawText(12, 255, 0.46f, kTextDim, message, 456);
    geEndList();
    sceGuSync(0, 0);
    presentUiSurface();
}

void ui_shutdown() {
    coverDecoderStop();
    pspapp::coverCacheClear();
    imageTexture = CoverTexture{};
    releaseRenderResources();
    bitmapFontShutdown();
    titleFontShutdown();
    lyricFontShutdown();
    ui_restore_lcd();
    sceGuTerm();
}

void ui_prepare_playback() {
    // Decoded covers are cheap to reload after playback and can otherwise keep
    // nearly 1.8 MiB alive while FFmpeg needs reference pictures and RGB frames. The decoder thread
    // and its stack are released too; the first cover lookup after playback starts it again.
    coverDecoderStop();
#if !BILI_EXTENDED_FEATURES
    pspapp::coverCacheClear();
#endif
    std::lock_guard<std::mutex> lock(coverMutex);
    for (auto& cover : covers) cover = CoverSlot{};
    // The UI is idle here (the last frame has been presented), so the GE no longer reads these.
    imageKey.clear();
    imageTexture = CoverTexture{};
    releaseRenderResources();
}

void ui_resume() {
    ui_sync_tv_out();
    configureUiDisplay();
}

void ui_dialog_frame() {
    beginFrame();
    sceGuClearColor(kBackground);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}

void ui_dialog_present() {
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    presentUiSurface();
}

void drawUpdateNotice(const pspapp::App& app) {
    const auto locale = app.preferences().locale;
    const bool failed = app.noticeFailed();
    const bool mat = app.preferences().shellLayout();
    fillRect(0, 0, kWidth, kHeight, color(0, 0, 0, 150));
    if (mat) {
        fillRounded(26, 28, 432, 224, shellRadius(4), kMatShadowStrong);
        drawMaterialOutlinedRect(24, 24, 432, 224, 4, kLine, kPanel);
    } else {
        fillRect(24, 24, 432, 224, kPanel);
        fillRect(24, 24, 432, 2, failed ? kPink : kText);
    }
    drawText(36, 34, 0.9f, failed ? kPink : kText,
             pspapp::text(failed ? pspapp::TextId::notice_failed_title : pspapp::TextId::notice_applied_title, locale), 408);
    const std::string message = failed
        ? pspapp::text(pspapp::TextId::notice_failed_text, locale)
        : pspapp::formatText(pspapp::TextId::notice_applied_text, locale, {{"version", app.updateVersionNow()}});
    drawWrapped(36, 64, 0.7f, kText, message, 408, 3, 18);
    if (!app.noticeLog().empty()) {
        drawText(36, 124, 0.5f, kTextDim, pspapp::text(pspapp::TextId::notice_log_title, locale), 408);
        int y = 140;
        for (const auto& line : app.noticeLog()) {
            y += std::max(1, drawWrapped(36, y, 0.5f, kTextDim, line, 408, 2, 14)) * 14;
            if (y > 214) break;
        }
    }
    drawText(36, 226, 0.7f, kPink, uiText(app, pspapp::TextId::notice_ok, {{"confirm", app.preferences().confirmButton()}}), 408);
}

void ui_render(const pspapp::App& app) {
#ifdef BILI_UI_FRAME_STATS
    const uint64_t statsStart = sceKernelGetSystemTimeWide();
    statSprites = statBatches = statGlyphMisses = statRestarts = 0;
    statGeWaitUs = 0;
    statListBytes = 0;
#endif
    applyPreferences(app.preferences());
    static unsigned coverGeneration = 0;
    if (coverGeneration != app.coverGeneration()) {
        // A reset slot has ticket 0, so a decode still in flight for it is discarded on publish.
        std::lock_guard<std::mutex> lock(coverMutex);
        for (auto& cover : covers)
            if (app.completedCoverKey().empty() ||
                (cover.key == app.completedCoverKey() && cover.state == CoverState::Failed))
                cover = CoverSlot{};
        coverGeneration = app.coverGeneration();
    }
    beginFrame();
    if (app.screen() != pspapp::Screen::Music) fillRect(0, 0, kWidth, kHeight, kBackground);
    materialChromeLeft = materialChromeBottom = 0;
    const int64_t nowMs = static_cast<int64_t>(sceKernelGetSystemTimeWide() / 1000);
    const bool hub = app.tileHubVisible();
    if (hub && !hubFx.wasVisible) hubFx.enterMs = nowMs;      // tiles flip in again
    hubFx.wasVisible = hub;
    const uint64_t pageKey = hub ? ~0ull : app.pageKey();
    if (pageKey != pageFx.key) {
        pageFx = PageFx{};
        pageFx.key = pageKey;
        pageFx.enterMs = nowMs;
    }
    if (!app.commentPage() && commentCache.valid) commentCache.clear();
    const bool tile = app.preferences().tileHome();
    listBounds = ListBounds{};
    if (app.screen() == pspapp::Screen::Browse && app.hasBrowse()) {
        drawBrowse(app);
    } else if (app.utilityPage()) {
        drawHeader(app);
        if (app.screen() == pspapp::Screen::LicenseText) drawLicenseText(app);
        else drawUtility(app);
    } else if (app.screen() == pspapp::Screen::Login) {
        drawLogin(app);
    } else if (app.screen() == pspapp::Screen::Detail) {
        if (app.preferences().shellLayout()) drawDetailMaterial(app);
        else if (tile) drawDetailTiles(app);
        else drawDetail(app);
    } else if (app.screen() == pspapp::Screen::Comments) {
        drawCommentList(app);
    } else if (app.screen() == pspapp::Screen::Music) {
        drawMusic(app, nowMs);
    } else if (hub) {
        if (app.preferences().metro()) drawHub(app, nowMs); else drawHubTiles(app, nowMs);
    } else {
        drawHeader(app);
        if (app.screen() == pspapp::Screen::Mine || app.tab() == pspapp::Tab::Mine) {
            if (!tile) drawMine(app);
            else if (app.preferences().metro()) drawMineTiles(app);
            else drawMineGrid(app);
        } else if (app.tab() == pspapp::Tab::Search) {
            if (tile && app.searchView() == pspapp::SearchView::Results && !app.cards().empty()) {
                if (app.preferences().metro()) drawVideoGrid(app); else drawVideoGridTiles(app);
            } else if (app.preferences().metro()) drawSearchMetro(app);
            else drawSearch(app);
        } else if (tile && !app.cards().empty()) {
            if (app.preferences().metro()) drawVideoGrid(app); else drawVideoGridTiles(app);
        }
        else drawCardGrid(app);
    }
    if ((materialMotion || app.preferences().tileHome()) && !hub) {
        // Clean fade-in transition without vertical squeeze distortion.
        const float t = static_cast<float>(nowMs - pageFx.enterMs) / (materialMotion ? 210.f : 160.f);
        if (t < 1.f) {
            markAnimating();
            const float veil = 1.f - mdDecelerate(t < 0.f ? 0.f : t);
            const int x = materialChromeLeft, y = materialChromeBottom;
            geSprite(TexState{}, x, y, kWidth - x, 247 - y, 0, 0,
                     (kBackground & 0x00ffffffu) | (static_cast<uint32_t>(veil * 255.f) << 24));
        }
    }
    drawFooter(app);
    if (app.noticeVisible()) drawUpdateNotice(app);
    {
        const uint64_t frameNowUs = sceKernelGetSystemTimeWide();
        const bool busyAnim = frameAnimating || frameNowUs < animHoldUntilUs;
        const bool wasAnimating = uiAnimating.exchange(busyAnim, std::memory_order_relaxed);
        if (wasAnimating && !busyAnim && coverDecoder >= 0) sceKernelSignalSema(coverWake, 1);
    }
#ifdef BILI_UI_FRAME_STATS
    {   // CPU drawing time of this frame (excludes the vblank wait). Phase: E tile home entering,
        // H tile home, L launching a tile, P page entering, S page.
        const char phase = hub ? (app.tileLaunching() ? 'L' : (nowMs - hubFx.enterMs < 500 ? 'E' : 'H'))
                         : (nowMs - pageFx.enterMs < 200 ? 'P' : 'S');
        WLOG_D(WLC_CLIENT, "UIFRAME %c %u", phase, static_cast<unsigned>(sceKernelGetSystemTimeWide() - statsStart));
        WLOG_D(WLC_CLIENT, "UIGE sprites=%u batches=%u list_bytes=%u glyph_misses=%u restarts=%u wait_us=%u", statSprites,
               statBatches, static_cast<unsigned>(statListBytes), statGlyphMisses, statRestarts,
               static_cast<unsigned>(statGeWaitUs));
    }
#endif
    presentFrame();
}

bool ui_is_animating() {
    return uiAnimating.load(std::memory_order_relaxed);
}

void ui_notify_input() {
    const uint64_t hold = sceKernelGetSystemTimeWide() + 260000;
    if (hold > animHoldUntilUs) animHoldUntilUs = hold;
    uiAnimating.store(true, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------
// Built-in pinyin keyboard. The PSP system keyboard only offers Chinese input when the console
// language is Chinese, so this screen provides pinyin input on any firmware. It is drawn with the
// same CPU primitives as the rest of the UI and driven by the d-pad.
// ---------------------------------------------------------------------------------------------
namespace {

struct ImeKeySpec {
    enum Kind { Char, Shift, Backspace, Mode, Symbols, Space, Done } kind;
    std::string label;
    int units; // width in tenths of a key
};

using ImeRows = std::vector<std::vector<ImeKeySpec>>;

ImeRows imeRows(bool symbols, bool chinese, const std::string& spaceLabel, const std::string& doneLabel) {
    ImeRows rows(4);
    auto chars = [](std::vector<ImeKeySpec>& row, const char* const* items, size_t count) {
        for (size_t i = 0; i < count; ++i) row.push_back({ImeKeySpec::Char, items[i], 10});
    };
    if (!symbols) {
        static const char* const first[] = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"};
        static const char* const second[] = {"a", "s", "d", "f", "g", "h", "j", "k", "l"};
        static const char* const third[] = {"z", "x", "c", "v", "b", "n", "m"};
        chars(rows[0], first, 10);
        chars(rows[1], second, 9);
        rows[2].push_back({ImeKeySpec::Shift, "Aa", 15});
        chars(rows[2], third, 7);
        rows[2].push_back({ImeKeySpec::Backspace, "\xE2\x86\x90", 15});
    } else {
        static const char* const digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
        static const char* const cnA[] = {"\xEF\xBC\x8C", "\xE3\x80\x82", "\xEF\xBC\x9F", "\xEF\xBC\x81",
            "\xE3\x80\x81", "\xEF\xBC\x9A", "\xEF\xBC\x9B", "\xE2\x80\xA6", "\xEF\xBD\x9E", "\xC2\xB7"};
        static const char* const cnB[] = {"\xEF\xBC\x88", "\xEF\xBC\x89", "\xE3\x80\x8A", "\xE3\x80\x8B",
            "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x94"};
        static const char* const enA[] = {",", ".", "?", "!", "'", ":", ";", "-", "_", "/"};
        static const char* const enB[] = {"(", ")", "\"", "@", "#", "&", "*", "+", "="};
        chars(rows[0], digits, 10);
        if (chinese) { chars(rows[1], cnA, 10); chars(rows[2], cnB, 9); }
        else { chars(rows[1], enA, 10); chars(rows[2], enB, 9); }
        rows[2].push_back({ImeKeySpec::Backspace, "\xE2\x86\x90", 10});
    }
    rows[3].push_back({ImeKeySpec::Mode, chinese ? "\xE4\xB8\xAD" : "EN", 15});
    rows[3].push_back({ImeKeySpec::Symbols, symbols ? "ABC" : "123", 15});
    rows[3].push_back({ImeKeySpec::Char, chinese ? "\xEF\xBC\x8C" : ",", 10});
    rows[3].push_back({ImeKeySpec::Space, spaceLabel, 30});
    rows[3].push_back({ImeKeySpec::Char, chinese ? "\xE3\x80\x82" : ".", 10});
    rows[3].push_back({ImeKeySpec::Done, doneLabel, 20});
    return rows;
}

constexpr int kImeKeyX = 20, kImeKeyUnit = 44, kImeKeyY = 122, kImeKeyH = 28, kImeKeyPitch = 30;

struct ImeRect { int x, w; };

ImeRect imeKeyRect(const std::vector<ImeKeySpec>& row, size_t index) {
    int total = 0, before = 0;
    for (size_t i = 0; i < row.size(); ++i) {
        total += row[i].units;
        if (i < index) before += row[i].units;
    }
    const int start = kImeKeyX + (10 * kImeKeyUnit - total * kImeKeyUnit / 10) / 2;
    const int x = start + before * kImeKeyUnit / 10;
    const int right = start + (before + row[index].units) * kImeKeyUnit / 10;
    return {x, right - x - 3};
}

// Splits UTF-8 text into single characters.
std::vector<std::string> imeChars(const std::string& text) {
    std::vector<std::string> out;
    for (size_t i = 0; i < text.size();) {
        size_t length = 1;
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead >= 0xF0) length = 4; else if (lead >= 0xE0) length = 3; else if (lead >= 0xC0) length = 2;
        out.push_back(text.substr(i, length));
        i += length;
    }
    return out;
}

// Runs the keyboard until the user finishes or cancels. `text` is edited in place.
bool imeScreen(const std::string& title, std::string& text, size_t limit, pspapp::PinyinDictionary& dictionary) {
    using namespace pspapp;
    const Locale locale = uiLocale;
    const std::string spaceLabel = pspapp::text(TextId::ime_space, locale);
    const std::string doneLabel = pspapp::text(TextId::ime_done, locale);
    const std::string hint = formatText(TextId::ime_hint, locale,
        {{"confirm", buttonGlyph(confirmWithCirclePreference ? ControllerButton::Circle : ControllerButton::Cross)},
         {"back", buttonGlyph(confirmWithCirclePreference ? ControllerButton::Cross : ControllerButton::Circle)}});
    const unsigned confirmButton = confirmWithCirclePreference ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    const unsigned backButton = confirmWithCirclePreference ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;

    PinyinIme ime(dictionary);
    bool chinese = true, shift = false, symbols = false, inCandidates = false;
    size_t row = 0, col = 0, candidateCursor = 0;
    std::vector<size_t> pageStarts{0};
    ImeRows rows = imeRows(symbols, chinese, spaceLabel, doneLabel);
    unsigned frame = 0;
    unsigned previous = ~0u;
    uint64_t repeatAt = 0, backRepeatAt = 0;
    bool done = false, accepted = false;

    auto room = [&](const std::string& extra) { return utf8Length(text) + utf8Length(extra) <= limit; };
    auto append = [&](const std::string& extra) { if (!extra.empty() && room(extra)) text += extra; };
    auto resetPaging = [&] { pageStarts.assign(1, 0); candidateCursor = 0; inCandidates = false; };
    auto rebuildRows = [&] {
        rows = imeRows(symbols, chinese, spaceLabel, doneLabel);
        row = std::min(row, rows.size() - 1);
        col = std::min(col, rows[row].size() - 1);
    };
    auto pageEnd = [&](size_t start) {
        const auto& list = ime.candidates();
        int used = 0;
        size_t i = start;
        for (; i < list.size() && i - start < 9; ++i) {
            const int width = bitmapMeasure(list[i].text, 16) + 16;
            if (i > start && used + width > 396) break;
            used += width;
        }
        return i;
    };
    auto pick = [&](size_t index) {
        if (ime.choose(index)) append(ime.takeCommit());
        resetPaging();
    };
    auto flushRaw = [&] { if (ime.composing()) { append(ime.commitRaw()); resetPaging(); } };
    auto flushBest = [&] {
        if (!ime.candidates().empty() && ime.choose(pageStarts.back())) append(ime.takeCommit());
        flushRaw();
        resetPaging();
    };
    auto backspace = [&](bool fromBackButton) {
        if (ime.composing()) {
            ime.backspace();
            if (ime.buffer().empty()) append(ime.takeCommit());
            resetPaging();
        } else if (!text.empty()) utf8PopBack(text);
        else if (fromBackButton) done = true;
    };
    auto pressKey = [&](const ImeKeySpec& key) {
        switch (key.kind) {
            case ImeKeySpec::Char: {
                const bool letter = !symbols && key.label.size() == 1 && std::isalpha(static_cast<unsigned char>(key.label[0]));
                if (letter && chinese && !shift) {
                    if (ime.addLetter(key.label[0])) resetPaging();
                } else if (letter) {
                    flushRaw();
                    append(shift ? std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(key.label[0]))))
                                 : key.label);
                    shift = false;
                } else {
                    flushBest();
                    append(key.label);
                }
                break;
            }
            case ImeKeySpec::Shift: shift = !shift; break;
            case ImeKeySpec::Backspace: backspace(false); break;
            case ImeKeySpec::Mode: flushRaw(); chinese = !chinese; rebuildRows(); break;
            case ImeKeySpec::Symbols: flushBest(); symbols = !symbols; rebuildRows(); break;
            case ImeKeySpec::Space:
                if (ime.composing()) {
                    if (!ime.candidates().empty()) pick(pageStarts.back()); else flushRaw();
                } else append(" ");
                break;
            case ImeKeySpec::Done: flushRaw(); done = accepted = true; break;
        }
    };
    auto move = [&](int dx, int dy) {
        if (inCandidates) {
            const auto& list = ime.candidates();
            if (dy > 0) { inCandidates = false; return; }
            if (dx < 0) {
                if (candidateCursor > pageStarts.back()) --candidateCursor;
                else if (pageStarts.size() > 1) { pageStarts.pop_back(); candidateCursor = pageEnd(pageStarts.back()) - 1; }
            } else if (dx > 0) {
                if (candidateCursor + 1 < pageEnd(pageStarts.back())) ++candidateCursor;
                else if (pageEnd(pageStarts.back()) < list.size()) {
                    pageStarts.push_back(pageEnd(pageStarts.back()));
                    candidateCursor = pageStarts.back();
                }
            }
            return;
        }
        if (dx) {
            const size_t count = rows[row].size();
            col = (col + count + (dx < 0 ? count - 1 : 1)) % count;
        } else if (dy < 0 && row == 0) {
            if (!ime.candidates().empty()) { inCandidates = true; candidateCursor = pageStarts.back(); }
        } else if (dy) {
            const ImeRect now = imeKeyRect(rows[row], col);
            const int centre = now.x + now.w / 2;
            row = static_cast<size_t>(std::max(0, std::min(static_cast<int>(rows.size()) - 1, static_cast<int>(row) + dy)));
            int best = 1 << 30;
            for (size_t i = 0; i < rows[row].size(); ++i) {
                const ImeRect rect = imeKeyRect(rows[row], i);
                const int distance = std::abs(rect.x + rect.w / 2 - centre);
                if (distance < best) { best = distance; col = i; }
            }
        }
    };
    auto pageCandidates = [&](int direction) {
        if (ime.candidates().empty()) return;
        if (direction > 0 && pageEnd(pageStarts.back()) < ime.candidates().size()) {
            pageStarts.push_back(pageEnd(pageStarts.back()));
            candidateCursor = pageStarts.back();
        } else if (direction < 0 && pageStarts.size() > 1) {
            pageStarts.pop_back();
            candidateCursor = pageStarts.back();
        }
    };

    while (!done) {
        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(&pad, 1);
        const uint64_t now = sceKernelGetSystemTimeWide();
        unsigned pressed = pad.Buttons & ~previous;
        const unsigned direction = pad.Buttons & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_UP | PSP_CTRL_DOWN);
        if (!(pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_UP | PSP_CTRL_DOWN))) {
            if (direction && now >= repeatAt && direction == (previous & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_UP | PSP_CTRL_DOWN)))
                { pressed |= direction; repeatAt = now + 90000; }
        } else repeatAt = now + 350000;
        // Holding the back button keeps deleting; the first press is handled below.
        if ((pad.Buttons & backButton) && (previous & backButton) && !inCandidates) {
            if (now >= backRepeatAt && (ime.composing() || !text.empty())) {
                backspace(false);
                backRepeatAt = now + 70000;
            }
        } else if (pressed & backButton) backRepeatAt = now + 400000;
        previous = pad.Buttons;

        if (pressed & PSP_CTRL_START) { flushRaw(); done = accepted = true; }
        else if (pressed & PSP_CTRL_SELECT) done = true;
        else if (pressed & backButton) {
            if (inCandidates) inCandidates = false; else backspace(true);
        } else if (pressed & confirmButton) {
            if (inCandidates) pick(candidateCursor); else pressKey(rows[row][col]);
        } else if (pressed & PSP_CTRL_SQUARE) {
            pressKey({ImeKeySpec::Space, "", 0});
        } else if (pressed & PSP_CTRL_TRIANGLE) {
            flushRaw(); chinese = !chinese; rebuildRows();
        } else if (pressed & PSP_CTRL_LTRIGGER) pageCandidates(-1);
        else if (pressed & PSP_CTRL_RTRIGGER) pageCandidates(1);
        else if (pressed & PSP_CTRL_LEFT) move(-1, 0);
        else if (pressed & PSP_CTRL_RIGHT) move(1, 0);
        else if (pressed & PSP_CTRL_UP) move(0, -1);
        else if (pressed & PSP_CTRL_DOWN) move(0, 1);

        // ----- draw -----
        // An ordinary frame: unlike ui_dialog_frame() (which closes the list so a system dialog can
        // draw), the list stays open so the sprites queued below are sent by presentFrame().
        beginFrame();
        fillRect(0, 0, kWidth, kHeight, kBackground);
        drawText(20, 4, 0.85f, kText, title, 330);
        const std::string counter = std::to_string(utf8Length(text) + utf8Length(ime.preedit())) + " / " + std::to_string(limit);
        drawText(380, 6, 0.5f, kTextDim, counter, 80);

        // Text field: the last two lines, with the pre-edit part in the accent colour.
        fillRect(20, 26, 440, 46, kPanel);
        std::vector<std::pair<std::string, bool>> glyphs;
        for (auto& c : imeChars(text)) glyphs.push_back({c, false});
        for (auto& c : imeChars(ime.preedit())) glyphs.push_back({c, true});
        std::vector<size_t> lineStarts{0};
        int lineX = 0;
        for (size_t i = 0; i < glyphs.size(); ++i) {
            const int width = bitmapMeasure(glyphs[i].first, 16);
            if (lineX + width > 420) { lineStarts.push_back(i); lineX = 0; }
            lineX += width;
        }
        const size_t firstLine = lineStarts.size() > 2 ? lineStarts.size() - 2 : 0;
        int caretX = 28, caretY = 30;
        for (size_t line = firstLine; line < lineStarts.size(); ++line) {
            const size_t end = line + 1 < lineStarts.size() ? lineStarts[line + 1] : glyphs.size();
            int x = 28;
            const int y = 30 + static_cast<int>(line - firstLine) * 20;
            for (size_t i = lineStarts[line]; i < end; ++i) {
                const int width = bitmapMeasure(glyphs[i].first, 16);
                drawText(x, y, 1.0f, glyphs[i].second ? kPink : kText, glyphs[i].first, 24);
                if (glyphs[i].second) fillRect(x, y + 17, width, 1, kPink);
                x += width;
            }
            caretX = x;
            caretY = y;
        }
        if ((frame / 30) % 2 == 0) fillRect(caretX, caretY + 1, 2, 16, kText);

        // Composing letters and the candidate bar.
        fillRect(20, 96, 440, 24, kPanel);
        if (ime.composing()) {
            drawText(26, 76, 0.7f, kTextDim, ime.buffer().empty() ? ime.chosen() : ime.buffer(), 420);
            const auto& list = ime.candidates();
            const size_t start = pageStarts.back(), end = pageEnd(start);
            int x = 24;
            for (size_t i = start; i < end; ++i) {
                const int width = bitmapMeasure(list[i].text, 16) + 16;
                const bool selected = inCandidates && i == candidateCursor;
                if (selected) fillRect(x - 4, 97, width, 22, kPink);
                else if (i == start && !inCandidates) fillRect(x - 4, 117, width, 2, kPink);
                drawText(x + 4, 99, 1.0f, selected ? color(255, 255, 255) : kText, list[i].text, width);
                x += width;
            }
            if (start > 0) drawText(446, 100, 0.7f, kTextDim, "<", 12);
            if (end < list.size()) drawText(452, 100, 0.7f, kTextDim, ">", 12);
        }

        // Keys.
        for (size_t r = 0; r < rows.size(); ++r) {
            for (size_t c = 0; c < rows[r].size(); ++c) {
                const ImeRect rect = imeKeyRect(rows[r], c);
                const int y = kImeKeyY + static_cast<int>(r) * kImeKeyPitch;
                const bool selected = !inCandidates && r == row && c == col;
                const auto& key = rows[r][c];
                const bool active = (key.kind == ImeKeySpec::Shift && shift);
                const uint32_t face = selected ? kPink : active ? kLine : kPanelRaised;
                fillRect(rect.x, y, rect.w, kImeKeyH, face);
                std::string label = key.label;
                if (key.kind == ImeKeySpec::Char && label.size() == 1 && shift && !symbols)
                    label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
                const uint32_t ink = selected ? color(255, 255, 255) : kText;
                const bool small = key.kind != ImeKeySpec::Char;
                const int size = small ? 12 : 16;
                const int width = bitmapMeasure(label, size);
                drawText(rect.x + std::max(0, (rect.w - width) / 2), y + (small ? 8 : 6), small ? 0.5f : 1.0f, ink, label, rect.w);
            }
        }
        {   // The hint is two lines (split at '\n') to fit the width with the button icons.
            const size_t split = hint.find('\n');
            drawText(8, 244, 0.5f, kTextDim, hint.substr(0, split), 464);
            if (split != std::string::npos) drawText(8, 257, 0.5f, kTextDim, hint.substr(split + 1), 464);
        }
        presentFrame();
        ++frame;
    }
    // Wait for the buttons to be released so the caller does not see this press.
    for (int guard = 0; guard < 120; ++guard) {
        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(&pad, 1);
        if (!(pad.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE | PSP_CTRL_START | PSP_CTRL_SELECT | PSP_CTRL_SQUARE | PSP_CTRL_TRIANGLE)))
            break;
        ui_dialog_frame();
        ui_dialog_present();
    }
    return accepted;
}

bool builtInKeyboardWanted() { return inputMethodPreference == pspapp::InputMethod::Pinyin; }

} // namespace

std::string ui_input_text(const std::string& title, const std::string& initial, bool* confirmed) {
    if (confirmed) *confirmed = false;
    if (builtInKeyboardWanted()) {
        pspapp::PinyinDictionary dictionary;
        if (dictionary.open("pinyin.dat")) {
            constexpr size_t kLimit = 96;
            std::string text = initial;
            while (pspapp::utf8Length(text) > kLimit) pspapp::utf8PopBack(text);
            const bool accepted = imeScreen(title, text, kLimit, dictionary);
            if (!accepted) return initial;
            if (confirmed) *confirmed = true;
            return text;
        }
        // No dictionary in the package: fall back to the system keyboard.
    }
    SceUtilityOskParams params{};
    SceUtilityOskData data{};
    unsigned short description[128]{};
    unsigned short input[128]{};
    unsigned short output[256]{};
    auto utf8ToUtf16 = [](const std::string& text, unsigned short* destination, size_t capacity) {
        size_t output = 0;
        for (size_t index = 0; index < text.size() && output + 2 < capacity;) {
            const unsigned char first = static_cast<unsigned char>(text[index]);
            uint32_t codepoint = first;
            size_t bytes = 1;
            if ((first & 0xE0) == 0xC0) {
                codepoint = first & 0x1F;
                bytes = 2;
            } else if ((first & 0xF0) == 0xE0) {
                codepoint = first & 0x0F;
                bytes = 3;
            } else if ((first & 0xF8) == 0xF0) {
                codepoint = first & 0x07;
                bytes = 4;
            }
            if (index + bytes > text.size()) break;
            for (size_t continuation = 1; continuation < bytes; ++continuation)
                codepoint = (codepoint << 6) | (static_cast<unsigned char>(text[index + continuation]) & 0x3F);
            if (codepoint <= 0xFFFF) {
                destination[output++] = static_cast<unsigned short>(codepoint);
            } else {
                codepoint -= 0x10000;
                destination[output++] = static_cast<unsigned short>(0xD800 + (codepoint >> 10));
                destination[output++] = static_cast<unsigned short>(0xDC00 + (codepoint & 0x3FF));
            }
            index += bytes;
        }
        destination[output] = 0;
    };
    utf8ToUtf16(title, description, sizeof(description) / sizeof(description[0]));
    utf8ToUtf16(initial, input, sizeof(input) / sizeof(input[0]));
    data.language = PSP_UTILITY_OSK_LANGUAGE_DEFAULT;
    data.inputtype = PSP_UTILITY_OSK_INPUTTYPE_ALL;
    data.lines = 1;
    data.unk_24 = 1;
    data.desc = description;
    data.intext = input;
    data.outtextlength = sizeof(output) / sizeof(output[0]);
    data.outtext = output;
    data.outtextlimit = 96;

    params.base.size = sizeof(params);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &params.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &params.base.buttonSwap);
    params.base.graphicsThread = 17;
    params.base.accessThread = 19;
    params.base.fontThread = 18;
    params.base.soundThread = 16;
    params.datacount = 1;
    params.data = &data;

#ifdef BILI_DEVICE_OSK_TEST
    FILE* log = std::fopen("osk.log", "w");
#else
    FILE* log = nullptr;
#endif
    const int init = sceUtilityOskInitStart(&params);
    if (log) {
        std::fprintf(log, "init=%d size=%u desc=%s\n", init, params.base.size, title.c_str());
        std::fflush(log);
    }
    if (init < 0) {
        if (log) std::fclose(log);
        ui_resume();
        return initial;
    }

    bool shutdown = false;
    int previous_state = -1;
    unsigned visible_frames = 0;
    for (;;) {
        ui_dialog_frame();
        const int state = sceUtilityOskGetStatus();
        if (log && state != previous_state) {
            std::fprintf(log, "state=%d\n", state);
            std::fflush(log);
            previous_state = state;
        }
        if (state == PSP_UTILITY_DIALOG_VISIBLE) {
            const int update = sceUtilityOskUpdate(1);
            if (log && visible_frames == 0)
                std::fprintf(log, "update=%d\n", update);
            ++visible_frames;
        } else if (state == PSP_UTILITY_DIALOG_QUIT && !shutdown) {
            const int stop = sceUtilityOskShutdownStart();
            if (log) std::fprintf(log, "shutdown=%d\n", stop);
            shutdown = true;
        } else if (state == PSP_UTILITY_DIALOG_NONE) {
            break;
        }
        if (log) std::fflush(log);
        ui_dialog_present();
    }
    if (log) {
        std::fprintf(log, "result=%d visible_frames=%u\n", data.result, visible_frames);
        std::fclose(log);
    }
    ui_resume();
    if (data.result != PSP_UTILITY_OSK_RESULT_CHANGED) return initial;

    if (confirmed) *confirmed = true;
    std::string result;
    for (int index = 0; index < data.outtextlength && output[index]; ++index) {
        uint32_t codepoint = output[index];
        if (codepoint >= 0xD800 && codepoint <= 0xDBFF && index + 1 < data.outtextlength) {
            const uint32_t low = output[index + 1];
            if (low >= 0xDC00 && low <= 0xDFFF) {
                codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                ++index;
            }
        }
        if (codepoint < 0x80) {
            result.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }
    return result;
}
