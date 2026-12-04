#pragma once
#include <cstddef>

namespace pspapp {
struct LicenseEntry { const char* title; const char* file; };
inline constexpr LicenseEntry settingsLicenses[] = {
    {"文泉驿微米黑 · 版权", "wqy.txt"},
    {"文泉驿微米黑 · Apache 2.0", "wqy-apache-2.0.txt"},
    {"思源黑体 Heavy · OFL", "source-han-sans-ofl.txt"},
    {"Google Noto Fonts · OFL", "noto-ofl.txt"},
    {"Wiliwili · GPL", "wiliwili.txt"},
    {"Wiliwili 素材 · GPL", "wiliwili-assets.txt"},
    {"FFmpeg · LGPL", "ffmpeg.txt"},
    {"curl · MIT", "curl.txt"},
    {"二维码生成器 · MIT", "qrcodegen.txt"},
    {"psp-media-engine-mist · MIT", "me-mist.txt"},
    {"psp-media-engine-custom-core · MIT", "me-custom-core.txt"},
    {"rime-ice 拼音词库 · GPL", "rime-ice.txt"},
};
inline constexpr size_t settingsLicenseCount = sizeof(settingsLicenses) / sizeof(settingsLicenses[0]);
inline constexpr size_t settingsLicensesPerPage = 8;
} // namespace pspapp
