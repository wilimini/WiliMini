#include "preferences.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    assert(argc == 3);
    const char* path = argv[1];
    const int defaultFrames = std::atoi(argv[2]);
    assert(defaultFrames == 2 || defaultFrames == 4 || defaultFrames == 8);
    pspapp::Preferences value;
    // Existing version-1 settings must still load after adding playback buffers.
    std::ofstream(path) << R"({"version":1,"dark_theme":true,"body_size":16,"show_covers":false,"slow_repeat":true})";
    assert(pspapp::loadPreferences(path, value));
    assert(value.playbackBufferFrames == defaultFrames && value.darkTheme && value.bodySize == 16);
    // Files saved before the ME backend setting existed use the Custom Core default.
    assert(value.meBackend == pspapp::MeBackend::CustomCore);
    for (auto backend : {pspapp::MeBackend::Mist, pspapp::MeBackend::CustomCore}) {
        value.meBackend = backend;
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences restored;
        assert(pspapp::loadPreferences(path, restored) && restored.meBackend == backend);
    }
    for (int frames : {2, 4, 8, 16}) {
        value.playbackBufferFrames = frames;
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences restored;
        assert(pspapp::loadPreferences(path, restored));
        const int expected = (defaultFrames <= 4 && frames > 4) ? 4 : frames;
        assert(restored.playbackBufferFrames == expected && restored.darkTheme);
    }
    value.playbackBufferFrames = 3;
    assert(!pspapp::savePreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"playback_buffer_frames":3})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"playback_buffer_frames":"8"})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"me_backend":"unknown"})";
    assert(!pspapp::loadPreferences(path, value));
    // The removed pixel-format setting is ignored, whatever an older build saved.
    for (const char* format : {"rgb565", "rgba8888", "unknown"}) {
        std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"playback_pixel_format":")"
                            << format << R"("})";
        assert(pspapp::loadPreferences(path, value));
    }
    assert(pspapp::savePreferences(path, value));
    {
        std::ifstream saved(path);
        const std::string text((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
        assert(text.find("playback_pixel_format") == std::string::npos);
    }
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"me_backend":1})";
    assert(!pspapp::loadPreferences(path, value));
    // Files saved before the log settings existed keep the normal level and no overrides.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false})";
    assert(pspapp::loadPreferences(path, value));
    assert(value.logLevel == pspapp::LogVerbosity::Info && value.logChannels.empty());
    for (auto level : {pspapp::LogVerbosity::Error, pspapp::LogVerbosity::Warn,
                       pspapp::LogVerbosity::Info, pspapp::LogVerbosity::Debug}) {
        value.logLevel = level;
        value.logChannels = "net=debug, player=warn";
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences restored;
        assert(pspapp::loadPreferences(path, restored));
        assert(restored.logLevel == level && restored.logChannels == "net=debug, player=warn");
    }
    // Log files are off by default, round-trip when on, and must be a real boolean.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false})";
    assert(pspapp::loadPreferences(path, value) && !value.saveLogFiles);
    value.saveLogFiles = true;
    assert(pspapp::savePreferences(path, value));
    pspapp::Preferences filesRestored;
    assert(pspapp::loadPreferences(path, filesRestored) && filesRestored.saveLogFiles);
    value.saveLogFiles = false;
    assert(pspapp::savePreferences(path, value));
    assert(pspapp::loadPreferences(path, filesRestored) && !filesRestored.saveLogFiles);
    // Update source: Codeberg by default, both choices round-trip, unknown values keep the default.
    pspapp::Preferences channelValue;
    assert(pspapp::loadPreferences(path, channelValue) && channelValue.updateChannel == 1);
    channelValue.updateChannel = 0;
    assert(pspapp::savePreferences(path, channelValue));
    pspapp::Preferences channelRestored;
    assert(pspapp::loadPreferences(path, channelRestored) && channelRestored.updateChannel == 0);
    channelValue.updateChannel = 1;
    assert(pspapp::savePreferences(path, channelValue));
    assert(pspapp::loadPreferences(path, channelRestored) && channelRestored.updateChannel == 1);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"update_channel":"mirror"})";
    assert(pspapp::loadPreferences(path, channelRestored) && channelRestored.updateChannel == 1);
    // The home style defaults to Material when unspecified, round-trips, and is validated.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false})";
    assert(pspapp::loadPreferences(path, value) && value.homeStyle == pspapp::HomeStyle::Material && !value.tileHome());
    for (auto style : {pspapp::HomeStyle::Tiles, pspapp::HomeStyle::Metro,
                       pspapp::HomeStyle::Material, pspapp::HomeStyle::AppleHig,
                       pspapp::HomeStyle::Aero, pspapp::HomeStyle::Classic}) {
        value.homeStyle = style;
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences styleRestored;
        assert(pspapp::loadPreferences(path, styleRestored) && styleRestored.homeStyle == style);
        assert(styleRestored.tileHome() ==
               (style == pspapp::HomeStyle::Tiles || style == pspapp::HomeStyle::Metro));
        assert(styleRestored.metro() == (style == pspapp::HomeStyle::Metro));
        assert(styleRestored.material() == (style == pspapp::HomeStyle::Material));
        assert(styleRestored.appleHig() == (style == pspapp::HomeStyle::AppleHig));
        assert(styleRestored.aero() == (style == pspapp::HomeStyle::Aero));
        assert(styleRestored.shellLayout() ==
               (style == pspapp::HomeStyle::Material || style == pspapp::HomeStyle::AppleHig ||
                style == pspapp::HomeStyle::Aero));
    }
    // Removed Carbon theme falls back cleanly to Material when loaded from older settings.json.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"home_style":"carbon"})";
    assert(pspapp::loadPreferences(path, value) && value.homeStyle == pspapp::HomeStyle::Material);
    // The input method defaults to Auto, round-trips and is validated.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false})";
    assert(pspapp::loadPreferences(path, value) && value.inputMethod == pspapp::InputMethod::Pinyin);
    for (auto method : {pspapp::InputMethod::System, pspapp::InputMethod::Pinyin}) {
        value.inputMethod = method;
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences methodRestored;
        assert(pspapp::loadPreferences(path, methodRestored) && methodRestored.inputMethod == method);
    }
    // An earlier build wrote "auto"; it loads as the built-in keyboard.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"input_method":"auto"})";
    assert(pspapp::loadPreferences(path, value) && value.inputMethod == pspapp::InputMethod::Pinyin);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"input_method":"kana"})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"input_method":1})";
    assert(!pspapp::loadPreferences(path, value));
    // The boolean written by the first tile build means the Tiles style.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"tile_home":true})";
    assert(pspapp::loadPreferences(path, value) && value.homeStyle == pspapp::HomeStyle::Tiles);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"tile_home":1})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"home_style":"grid"})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"home_style":2})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"log_files":"yes"})";
    assert(!pspapp::loadPreferences(path, value));
    // Channel overrides are plain words only; quotes, long text and unknown levels are rejected.
    value.logChannels = "net=\"me_backend\"";
    assert(!pspapp::savePreferences(path, value));
    value.logChannels = std::string(97, 'a');
    assert(!pspapp::savePreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"log_level":"loud"})";
    assert(!pspapp::loadPreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"log_channels":"a;b"})";
    assert(!pspapp::loadPreferences(path, value));
    // Music repeat defaults to 0 (RepeatMode::All), round-trips 0/1/2, and clamps out-of-range values.
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false})";
    assert(pspapp::loadPreferences(path, value) && value.musicRepeat == 0);
    for (int repeat : {0, 1, 2}) {
        value.musicRepeat = repeat;
        assert(pspapp::savePreferences(path, value));
        pspapp::Preferences repeatRestored;
        assert(pspapp::loadPreferences(path, repeatRestored) && repeatRestored.musicRepeat == repeat);
    }
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"music_repeat":9})";
    assert(pspapp::loadPreferences(path, value) && value.musicRepeat == 0);
    // Bidirectional stepping moves forward and backward across multi-value settings.
    value = pspapp::Preferences{};
    assert(value.homeStyle == pspapp::HomeStyle::Material);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, 1) &&
           value.homeStyle == pspapp::HomeStyle::AppleHig);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, 1) &&
           value.homeStyle == pspapp::HomeStyle::Aero);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, 1) &&
           value.homeStyle == pspapp::HomeStyle::Classic);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, -1) &&
           value.homeStyle == pspapp::HomeStyle::Aero);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, -1) &&
           value.homeStyle == pspapp::HomeStyle::AppleHig);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, -1) &&
           value.homeStyle == pspapp::HomeStyle::Material);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::HomeStyle, -1) &&
           value.homeStyle == pspapp::HomeStyle::Metro);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::LogLevel, -1) &&
           value.logLevel == pspapp::LogVerbosity::Warn);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::LogLevel, -1) &&
           value.logLevel == pspapp::LogVerbosity::Error);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::LogLevel, -1) &&
           value.logLevel == pspapp::LogVerbosity::Debug);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::LogLevel, 1) &&
           value.logLevel == pspapp::LogVerbosity::Error);
    if (defaultFrames <= 4) {
        value.playbackBufferFrames = 4;
        assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::PlaybackBufferFrames, 1) &&
               value.playbackBufferFrames == 2);
        assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::PlaybackBufferFrames, -1) &&
               value.playbackBufferFrames == 4);
    } else {
        value.playbackBufferFrames = 2;
        assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::PlaybackBufferFrames, -1) &&
               value.playbackBufferFrames == 16);
        assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::PlaybackBufferFrames, 1) &&
               value.playbackBufferFrames == 2);
    }
    assert(!pspapp::stepSettingPreference(value, pspapp::SettingItem::Wifi, 1));
    // Skip non-reference frames defaults to off (full frame rate) and persists cleanly.
    value = pspapp::Preferences{};
    assert(!value.skipNonRefFrames);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::SkipNonRefFrames, 1) &&
           value.skipNonRefFrames);
    assert(pspapp::savePreferences(path, value));
    pspapp::Preferences nonRefRestored;
    assert(pspapp::loadPreferences(path, nonRefRestored) && nonRefRestored.skipNonRefFrames);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::SkipNonRefFrames, -1) &&
           !value.skipNonRefFrames);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"skip_nonref_frames":"yes"})";
    assert(!pspapp::loadPreferences(path, nonRefRestored));
    // CPU clock defaults to 333 MHz, steps bidirectionally across safe PSP speeds, and persists.
    value = pspapp::Preferences{};
    assert(value.cpuClockMhz == 333);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::CpuClock, 1) &&
           value.cpuClockMhz == 133);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::CpuClock, 1) &&
           value.cpuClockMhz == 222);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::CpuClock, 1) &&
           value.cpuClockMhz == 266);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::CpuClock, 1) &&
           value.cpuClockMhz == 300);
    assert(pspapp::stepSettingPreference(value, pspapp::SettingItem::CpuClock, -1) &&
           value.cpuClockMhz == 266);
    assert(pspapp::savePreferences(path, value));
    pspapp::Preferences clockRestored;
    assert(pspapp::loadPreferences(path, clockRestored) && clockRestored.cpuClockMhz == 266);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"cpu_clock_mhz":999})";
    assert(!pspapp::loadPreferences(path, clockRestored));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"cpu_clock_mhz":"333"})";
    assert(!pspapp::loadPreferences(path, clockRestored));
    // TV screen scale X/Y default to 100%, persist in [80, 100], accept legacy tv_scale, and reject invalid values.
    assert(!pspapp::stepSettingPreference(value, pspapp::SettingItem::TvScreenSize, 1));
    value = pspapp::Preferences{};
    assert(value.tvScaleX == 100 && value.tvScaleY == 100);
    value.tvScaleX = 91;
    value.tvScaleY = 98;
    assert(pspapp::savePreferences(path, value));
    pspapp::Preferences tvRestored;
    assert(pspapp::loadPreferences(path, tvRestored) && tvRestored.tvScaleX == 91 && tvRestored.tvScaleY == 98);
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"tv_scale":90})";
    assert(pspapp::loadPreferences(path, tvRestored) && tvRestored.tvScaleX == 90 && tvRestored.tvScaleY == 90);
    value.tvScaleX = 79;
    assert(!pspapp::savePreferences(path, value));
    value.tvScaleX = 91;
    value.tvScaleY = 101;
    assert(!pspapp::savePreferences(path, value));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"tv_scale_x":75})";
    assert(!pspapp::savePreferences(path, value) && !pspapp::loadPreferences(path, tvRestored));
    std::ofstream(path) << R"({"version":1,"dark_theme":false,"body_size":14,"show_covers":true,"slow_repeat":false,"tv_scale_y":"90"})";
    assert(!pspapp::loadPreferences(path, tvRestored));
    std::remove(path);
    std::puts("Preference migration, round trips, invalid buffers and log settings: passed");
}
