#pragma once
#include "psp_video.h"
#include "playback_controls.h"
#include "preferences.hpp"
#include "services/danmaku.hpp"
#include "services/subtitles.hpp"
#include "bitmap_font.hpp"
#include "services/network.hpp"
#include "ge_yuv_renderer.hpp"
#include <pspkernel.h>
#include <memory>
#include <cstdlib>
#include <string>
#include <string_view>

namespace pspapp {
class PlaybackOsd {
public:
    PlaybackOsd(const std::string& title, const Preferences& preferences, const std::vector<DanmakuComment>& comments = {}, const std::vector<SubtitleTrack>& subtitles = {}, bool initializeDisplay = true, int tvOutMode = 0, bool tvAspect43 = false);
    ~PlaybackOsd();
    void enableNetwork(const std::string& bvid, uint64_t cid, uint64_t aid, HttpClient::Transport transport = {});
    int subtitleCount() const { return static_cast<int>(subtitles_.size()); }
    int prepareControls(const PspVideoSettings& settings, bool paused);
    PspVideoSettings settings() const { return controls_.settings; } // after play returns
    int requestedQuality() const { return requestedQuality_; } // after play returns
    PlaybackUiStatus uiStatus(const PspVideoStatus& status);
    const PspVideoPresenter* presenter() const { return &presenter_; }
private:
    PlaybackControls controls_{};
    SceUID controlLock_ = -1;
    int requestedQuality_ = 0;
    bool wasBuffering_ = false;
    void pollCommands(const PspVideoStatus& status, PspVideoCommand& command);
    Preferences preferences_;
    HttpClient::Transport overlayTransport_;
    std::string bvid_;
    uint64_t cid_ = 0, aid_ = 0;
    SceUID overlayThread_ = -1, overlayLock_ = -1;
    volatile int overlayStop_ = 0;
    bool overlayStarted_ = false, pendingComments_ = false;
    PlaybackOsd* pending_ = nullptr;
    int metadataCount_ = -1, requestedTrack_ = 0, overlayMessage_ = 0;
    int shownMessage_ = 0, subtitleMetadataMessage_ = 0;
    uint64_t messageUntil_ = 0;
    std::string overlayMessages_[6], startupLabels_[3];
    static int overlayEntry(SceSize size, void* arg);
    void loadOverlays();
    bool publish(PlaybackOsd* prepared, bool comments);
    void receiveOverlays();
    void updateSettings(PspVideoSettings& settings);
    struct Glyph { uint32_t cp; unsigned short u, v; unsigned char width, height, advance; };
    alignas(16) unsigned char atlas_[512 * 256]{};
    alignas(16) unsigned int palette_[256]{};
    alignas(16) unsigned int commands_[16384]{};
    Glyph glyphs_[300]{};
    struct Comment {
        int64_t timeMs = 0;
        unsigned color = 0xffffff;
        int mode = 1, width = 0, textureWidth = 0, lanes[3]{-1, -1, -1};
        std::unique_ptr<unsigned char, void(*)(void*)> pixels{nullptr, std::free};
    };
    std::vector<Comment> comments_;
    alignas(16) unsigned int commentPalette_[16]{};
    void cacheComments(const std::vector<DanmakuComment>& comments);
    void drawComments(const PlaybackUiStatus& status);
    void commentSprite(int x, int y, int width, unsigned color);
    std::vector<SubtitleTrack> subtitles_;
    std::vector<BitmapGlyph> subtitleGlyphs_;
    alignas(16) unsigned char subtitlePixels_[512 * 64 / 2]{};
    bool subtitleNarrow_ = false;
    int subtitleTrack_ = -1, subtitleCue_ = -1;
    void cacheSubtitles(const std::vector<SubtitleTrack>& tracks);
    void drawSubtitles(const PlaybackUiStatus& status);
    int tvOutMode_ = 0;
    bool tvAspect43_ = false;
    int screenW_ = 480, screenH_ = 272;
    unsigned count_ = 0, page_ = 1, cleanPage_ = 2;
    unsigned int lastFlipVcount_ = 0;
    uint64_t lastDraw_ = 0;
    uint64_t lastVolPoll_ = 0;
    uint64_t volumeUntil_ = 0;
    int lastVolume_ = -1;
    int lastMuted_ = -1;
    bool haveFrame_ = false;
    bool hasFlipped_ = false;
    bool lastHasOverlay_ = false;
    std::unique_ptr<uint8_t, void(*)(void*)> savedYuvBuf_{nullptr, std::free};
    size_t savedYuvCap_ = 0;
    PspVideoYuvFrame savedYuvDesc_{};
    bool haveSavedYuv_ = false;
    void saveYuvFrame(const PspVideoYuvFrame& src);
    GeYuvRenderer yuv_;
    std::string title_, seeking_, buffering_, qualityNames_[3];
    std::string menuLabels_[6], density_[3], on_, off_, noSubtitles_, display_;
    void icon(int x, int y, unsigned id);
    PspVideoPresenter presenter_{};
    void cache(const std::string& text);
    void text(int x, int y, std::string_view text, unsigned color, int right = 464, int size = 16);
    void rectangle(int x, int y, int w, int h, unsigned color);
    void gradient(int y, int height, unsigned topAlpha, unsigned bottomAlpha);
    int draw(const void* pixels, PspVideoPixelFormat format, const PlaybackUiStatus& status);
};
}
