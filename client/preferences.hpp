#pragma once
#include <cstddef>
#include <string>
#include "memory_budget.hpp"
#include "localization.hpp"

namespace pspapp {
enum class SettingItem : std::size_t {
    DarkTheme,
    HomeStyle,
    BodySize,
    ShowCovers,
    SlowRepeat,
    PlaybackBufferFrames,
    SkipNonRefFrames,
    MeBackend,
    CpuClock,
    ConfirmWithCircle,
    Language,
    InputMethod,
    LogLevel,
    LogFiles,
    Wifi,
    TvScreenSize,
    Update,
    About,
    Count
};
inline constexpr std::size_t settingsVisibleRows = 12;

// Values match ME_BACKEND_* in decoder/me/me_bridge.h and client/me_backend_select.h.
// The bootstrap loads the matching bridge PRX, so a change applies on next launch.
enum class MeBackend : int { Mist = 0, CustomCore = 1 };
const char* meBackendCode(MeBackend backend);

// Values match WiliLogLevel in platform/include/wili_log.h. Verbose is compiled out of
// production builds, so it is not offered. Applied immediately, no restart needed.
enum class LogVerbosity : int { Error = 1, Warn = 2, Info = 3, Debug = 4 };
const char* logVerbosityCode(LogVerbosity level);

// Home screen style. Tiles and Metro both use the tile home; Tiles shows cover grids on
// the sub-pages, Metro follows the web design with large titles and list rows. Material,
// AppleHig, and Aero share the rail + app-bar shell with distinct design systems.
enum class HomeStyle : int {
    Classic = 0,
    Tiles = 1,
    Metro = 2,
    Material = 3,
    AppleHig = 4,
    Aero = 5
};
const char* homeStyleCode(HomeStyle style);

// Text entry: the built-in pinyin keyboard (default) or the PSP system keyboard.
enum class InputMethod : int { Pinyin = 0, System = 1 };
const char* inputMethodCode(InputMethod method);

struct Preferences {
    bool darkTheme = false;
    int bodySize = 14;
    bool showCovers = true;
    bool slowRepeat = false;
    // Music mode repeat: 0 all, 1 one, 2 once (MusicQueue's RepeatMode order).
    int musicRepeat = 0;
    // Decoded frames queued for presentation; each keeps one decoder picture.
    int playbackBufferFrames = defaultPlaybackBufferFrames();
    // Off by default (decode all frames via AVDISCARD_DEFAULT for full frame rate).
    // Turning on skips non-reference frames (AVDISCARD_NONREF) to save CPU on heavy videos.
    bool skipNonRefFrames = false;
    MeBackend meBackend = MeBackend::CustomCore;
    // PSP CPU frequency in MHz (133, 222, 266, 300, 333); bus runs at cpu/2.
    int cpuClockMhz = 333;
    bool confirmWithCircle = false;
    // Release source for Settings > Check for updates: 0 GitHub, 1 Codeberg (no automatic fallback).
    int updateChannel = 1;
    Locale locale = Locale::ZhHans;
    LogVerbosity logLevel = LogVerbosity::Info;
    // Off by default: no log text is written to the Memory Stick unless this is on.
    bool saveLogFiles = false;
    // Chosen in Settings; defaults to Material.
    HomeStyle homeStyle = HomeStyle::Material;
    InputMethod inputMethod = InputMethod::Pinyin;
    bool tileHome() const { return homeStyle == HomeStyle::Tiles || homeStyle == HomeStyle::Metro; }
    bool metro() const { return homeStyle == HomeStyle::Metro; }
    bool material() const { return homeStyle == HomeStyle::Material; }
    bool appleHig() const { return homeStyle == HomeStyle::AppleHig; }
    bool aero() const { return homeStyle == HomeStyle::Aero; }
    bool shellLayout() const {
        return homeStyle == HomeStyle::Material || homeStyle == HomeStyle::AppleHig ||
               homeStyle == HomeStyle::Aero;
    }
    // Optional per-channel overrides such as "net=debug,player=warn". Edited by hand in
    // settings.json and preserved on save; see wili_log_configure().
    std::string logChannels;
    // TV-out display area horizontal/vertical scale percentages (80..100, default 100 = full 720x480).
    int tvScaleX = 100;
    int tvScaleY = 100;

    const char* confirmButton() const {
        return buttonGlyph(confirmWithCircle ? ControllerButton::Circle : ControllerButton::Cross);
    }
    const char* backButton() const {
        return buttonGlyph(confirmWithCircle ? ControllerButton::Cross : ControllerButton::Circle);
    }
};

// Returns true if `mhz` is one of the supported PSP CPU frequency steps.
bool validCpuClockMhz(int mhz);
// Steps a toggle/cycle setting in `direction` (-1 left/previous, +1 right/next).
// Returns false if the item does not cycle (e.g. action rows or locked 2-frame buffer).
bool stepSettingPreference(Preferences& preferences, SettingItem item, int direction = 1);
// Missing files use defaults; malformed files are reported without overwriting them.
bool loadPreferences(const char* path, Preferences& preferences);
bool savePreferences(const char* path, const Preferences& preferences);
} // namespace pspapp
