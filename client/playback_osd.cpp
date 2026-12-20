#include "playback_osd.hpp"
#include "bitmap_font.hpp"
#include "services/network.hpp"
#include "bilibili.h"
#include "wili_sys.h"
#include "assets/player_icons.generated.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <malloc.h>
#include <pspdmac.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <psppower.h>
#include <psprtc.h>

namespace pspapp {
namespace {
constexpr unsigned frameBytes = 512 * 272 * 4;
constexpr unsigned tvFrameBytes = 768 * 480 * 4;
constexpr unsigned tvLacedBytes = 768 * 503 * 4;
void* vram(unsigned offset) { return reinterpret_cast<void*>(0x44000000u + offset); }
void timestamp(char* value, size_t size, int64_t ms) {
    const auto seconds = std::max<int64_t>(0, ms) / 1000;
    if (seconds >= 3600)
        std::snprintf(value, size, "%lld:%02lld:%02lld", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else std::snprintf(value, size, "%02lld:%02lld", seconds / 60, seconds % 60);
}
bool isInterlacedTvMode(int mode) {
    return mode == WILI_TV_OUT_COMPOSITE_INTERLACED ||
           mode == WILI_TV_OUT_COMPONENT_INTERLACED;
}
}
PlaybackOsd::PlaybackOsd(const std::string& title, const Preferences& preferences, const std::vector<DanmakuComment>& comments, const std::vector<SubtitleTrack>& subtitles, bool initializeDisplay, int tvOutMode, bool tvAspect43)
    : preferences_(preferences),
      tvOutMode_(tvOutMode),
      tvAspect43_(tvAspect43),
      screenW_(tvOutMode > 0 ? 720 : 480),
      screenH_(tvOutMode > 0 ? 480 : 272),
      title_(title) {
    const bool en = preferences.locale == Locale::EnUs;
    seeking_ = en ? "Seek preview" : "跳转预览";
    buffering_ = en ? "Seeking..." : "正在定位…";
    menuLabels_[0] = en ? "Quality" : "画质";
    menuLabels_[1] = en ? "Danmaku" : "弹幕";
    menuLabels_[2] = en ? "Density" : "密度";
    menuLabels_[3] = en ? "Opacity" : "不透明度";
    menuLabels_[4] = en ? "Subtitles" : "字幕";
    menuLabels_[5] = en ? "Speed" : "倍速";
    display_ = en ? "Show" : "显示";
    noSubtitles_ = en ? "Unavailable" : "暂无可用字幕";
    density_[0] = en ? "Low" : "稀疏";
    density_[1] = en ? "Medium" : "适中";
    density_[2] = en ? "High" : "密集";
    on_ = en ? "On" : "开"; off_ = en ? "Off" : "关";
    for (unsigned i = 0; i < 4; ++i) {
        unsigned u = i * 20;
        glyphs_[count_++] = {0xf000 + i, static_cast<unsigned short>(u), 0, 20, 20, 20};
        for (unsigned y = 0; y < 20; ++y)
            std::memcpy(atlas_ + y * 512 + u, player_icons::alpha[i] + y * 20, 20);
    }
    qualityNames_[0] = en ? "360P" : "360P 流畅";
    qualityNames_[1] = en ? "480P" : "480P 清晰";
    qualityNames_[2] = en ? "720P" : "720P 高清";
    for (const auto& label : qualityNames_) cache(label);
    cache("P");
    cache(display_); cache(noSubtitles_); cache(on_); cache(off_); cache(buffering_);
    for (const auto& label : menuLabels_) cache(label);
    for (const auto& label : density_) cache(label);
    cache(seeking_);
    cache("0123456789:/- ?p%.x"); cache(title_);
    overlayMessages_[1] = en ? "Danmaku unavailable" : "弹幕加载失败";
    overlayMessages_[2] = en ? "Subtitles unavailable" : "字幕加载失败";
    overlayMessages_[3] = en ? "Loading subtitles..." : "正在加载字幕…";
    overlayMessages_[4] = en ? "Subtitles loaded" : "字幕已加载";
    overlayMessages_[5] = en ? "Login for subtitles" : "登录后可查看字幕";
    startupLabels_[0] = en ? "Connecting video..." : "正在连接视频源…";
    startupLabels_[1] = en ? "Preparing audio..." : "正在准备音频…";
    startupLabels_[2] = en ? "Buffering first frame..." : "正在缓冲首帧…";
    for (const auto& label : overlayMessages_) cache(label);
    for (const auto& label : startupLabels_) cache(label);
    for (unsigned i = 0; i < 256; ++i) palette_[i] = (i << 24) | 0x00ffffff;
    cacheComments(comments);
    cacheSubtitles(subtitles);
    for (unsigned i = 0; i < 16; ++i) commentPalette_[i] = (i * 17u << 24) | 0xffffff;
    sceKernelDcacheWritebackRange(commentPalette_, sizeof(commentPalette_));
    sceKernelDcacheWritebackRange(atlas_, sizeof(atlas_));
    sceKernelDcacheWritebackRange(palette_, sizeof(palette_));
    if (initializeDisplay) {
        if (tvOutMode_ > 0) {
            page_ = 0;
            std::memset(vram(0), 0, tvFrameBytes);
            std::memset(vram(tvFrameBytes), 0,
                        isInterlacedTvMode(tvOutMode_) ? tvLacedBytes : tvFrameBytes);
        } else {
            // Third VRAM page holds only video on LCD, so hiding controls or redrawing
            // a paused frame never leaves stale text. No extra RGB allocation in RAM.
            std::memset(vram(2 * frameBytes), 0, frameBytes);
        }
    }
    pc_init(&controls_, sceKernelGetSystemTimeWide(), 0);
    presenter_ = {this, [](void* opaque, const void* pixels, PspVideoPixelFormat format,
                           const PspVideoStatus* status) {
        auto& self = *static_cast<PlaybackOsd*>(opaque);
        return self.draw(pixels, format, self.uiStatus(*status));
    }, [](void* opaque, const PspVideoStatus* status, PspVideoCommand* command) {
        static_cast<PlaybackOsd*>(opaque)->pollCommands(*status, *command);
    }};
}

int PlaybackOsd::prepareControls(const PspVideoSettings& settings, bool paused) {
    if (controlLock_ < 0)
        controlLock_ = sceKernelCreateSema("playback_ui", 0, 1, 1, nullptr);
    if (controlLock_ < 0) return controlLock_;
    pc_init(&controls_, sceKernelGetSystemTimeWide(), paused);
    controls_.settings = settings;
    controls_.settings.speed_pct = pc_speed_normalize(settings.speed_pct);
    if (controls_.settings.quality_count < 0 || controls_.settings.quality_count > 3)
        controls_.settings.quality_count = 0;
    for (int i = 0; i < controls_.settings.quality_count; ++i)
        if (controls_.settings.qualities[i] == controls_.settings.quality)
            controls_.quality_index = i;
    requestedQuality_ = 0;
    wasBuffering_ = false;
    return 0;
}

void PlaybackOsd::pollCommands(const PspVideoStatus& status, PspVideoCommand& command) {
    if (controlLock_ < 0) return;
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(&pad, 1);
    const auto back = preferences_.confirmWithCircle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
    const auto confirm = preferences_.confirmWithCircle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    unsigned keys = 0;
    if (pad.Buttons & back) keys |= PC_BACK;
    if (pad.Buttons & confirm) keys |= PC_CONFIRM;
    if (pad.Buttons & PSP_CTRL_START) keys |= PC_PAUSE;
    if (pad.Buttons & PSP_CTRL_TRIANGLE) keys |= PC_PANEL;
    if (pad.Buttons & PSP_CTRL_LEFT) keys |= PC_LEFT;
    if (pad.Buttons & PSP_CTRL_RIGHT) keys |= PC_RIGHT;
    if (pad.Buttons & PSP_CTRL_UP) keys |= PC_UP;
    if (pad.Buttons & PSP_CTRL_DOWN) keys |= PC_DOWN;
    if (pad.Buttons & PSP_CTRL_SQUARE) keys |= PC_DANMAKU;
    if (pad.Buttons & PSP_CTRL_LTRIGGER) keys |= PC_REWIND;
    if (pad.Buttons & PSP_CTRL_RTRIGGER) keys |= PC_FORWARD;
    if (!status.ready) keys &= ~(PC_LEFT | PC_RIGHT | PC_REWIND | PC_FORWARD);

    sceKernelWaitSema(controlLock_, 1, nullptr);
    auto& s = controls_;
    const int64_t now = sceKernelGetSystemTimeWide();
    if (wasBuffering_ && !status.buffering) {
        s.visible = 1;
        s.hide_at = now + 3000000;
    }
    wasBuffering_ = status.buffering;
    s.position_ms = status.position_ms;
    s.duration_ms = status.duration_ms;
    s.seekable = status.seekable && status.ready;
    s.speed_enabled = status.speed_supported;
    if (!s.speed_enabled && status.ready) s.settings.speed_pct = 100;
    updateSettings(s.settings);
    pc_analog(&s, status.ready ? pad.Lx : 128, status.ready ? pad.Ly : 128, now);
    const int action = pc_input(&s, keys, now);
    const int quality = pc_command(&s, action, now, &command);
    if (quality) requestedQuality_ = quality;
    sceKernelSignalSema(controlLock_, 1);
}

PlaybackUiStatus PlaybackOsd::uiStatus(const PspVideoStatus& status) {
    if (controlLock_ >= 0) sceKernelWaitSema(controlLock_, 1, nullptr);
    const auto& s = controls_;
    PlaybackUiStatus ui{status.position_ms, status.duration_ms, s.preview_ms,
        status.paused, s.visible, s.seeking, status.seekable, status.buffering,
        s.menu_open, s.menu_row,
        s.settings.quality_count > 0 ? s.settings.qualities[s.quality_index] : 0,
        s.settings, status.startup_stage, s.menu_value};
    ui.settings.speed_pct = status.speed_pct;
    if (controlLock_ >= 0) sceKernelSignalSema(controlLock_, 1);
    return ui;
}

PlaybackOsd::~PlaybackOsd() {
    if (controlLock_ >= 0) sceKernelDeleteSema(controlLock_);
    overlayStop_ = 1;
    if (overlayThread_ >= 0) {
        if (overlayStarted_) sceKernelWaitThreadEnd(overlayThread_, nullptr);
        sceKernelDeleteThread(overlayThread_);
    }
    delete pending_;
    if (overlayLock_ >= 0) sceKernelDeleteSema(overlayLock_);
}
void PlaybackOsd::saveYuvFrame(const PspVideoYuvFrame& src) {
#if BILI_EXTENDED_FEATURES
    if (!src.planes[0] || !src.planes[1] || !src.planes[2] ||
        src.width <= 1 || src.height <= 1 ||
        src.width > 1920 || src.height > 1088) return;
    const int yStride = (src.width + 15) & ~15;
    const int uvW = src.width / 2;
    const int uvH = src.height / 2;
    const int uvStride = (uvW + 15) & ~15;
    const size_t yBytes = static_cast<size_t>(yStride) * src.height;
    const size_t uvBytes = static_cast<size_t>(uvStride) * uvH;
    const size_t total = yBytes + 2 * uvBytes;
    if (total > savedYuvCap_) {
        auto* mem = static_cast<uint8_t*>(memalign(16, total));
        if (!mem) return;
        savedYuvBuf_.reset(mem);
        savedYuvCap_ = total;
    }
    uint8_t* dstY = savedYuvBuf_.get();
    uint8_t* dstU = dstY + yBytes;
    uint8_t* dstV = dstU + uvBytes;
    auto copyPlane = [](uint8_t* dst, int dstStride, const uint8_t* s, int srcStride, int w, int h) {
        if (dstStride == srcStride) {
            std::memcpy(dst, s, static_cast<size_t>(dstStride) * h);
        } else {
            for (int r = 0; r < h; ++r)
                std::memcpy(dst + static_cast<size_t>(r) * dstStride,
                            s + static_cast<size_t>(r) * srcStride,
                            static_cast<size_t>(w));
        }
    };
    copyPlane(dstY, yStride, src.planes[0], src.strides[0], src.width, src.height);
    copyPlane(dstU, uvStride, src.planes[1], src.strides[1], uvW, uvH);
    copyPlane(dstV, uvStride, src.planes[2], src.strides[2], uvW, uvH);
    sceKernelDcacheWritebackRange(savedYuvBuf_.get(), total);
    savedYuvDesc_ = {{dstY, dstU, dstV}, {yStride, uvStride, uvStride}, src.width, src.height};
    haveSavedYuv_ = true;
#else
    (void)src;
#endif
}
void PlaybackOsd::enableNetwork(const std::string& bvid, uint64_t cid, uint64_t aid, HttpClient::Transport transport) {
    if (!cid || overlayThread_ >= 0) return;
    bvid_ = bvid; cid_ = cid; aid_ = aid; overlayTransport_ = std::move(transport);
    overlayLock_ = sceKernelCreateSema("overlay_state", 0, 1, 1, nullptr);
    if (overlayLock_ < 0) return;
    overlayThread_ = sceKernelCreateThread("playback_overlays", overlayEntry, 0x28,
                                         224 * 1024, PSP_THREAD_ATTR_USER, nullptr);
}
int PlaybackOsd::overlayEntry(SceSize, void* arg) {
    auto* self = *static_cast<PlaybackOsd**>(arg);
    try { self->loadOverlays(); }
    catch (...) {
        sceKernelWaitSema(self->overlayLock_, 1, nullptr);
        self->overlayMessage_ = 2;
        self->metadataCount_ = 0;
        sceKernelSignalSema(self->overlayLock_, 1);
    }
    return 0;
}
bool PlaybackOsd::publish(PlaybackOsd* prepared, bool comments) {
    while (!overlayStop_) {
        sceKernelWaitSema(overlayLock_, 1, nullptr);
        if (!pending_) {
            pending_ = prepared; pendingComments_ = comments;
            sceKernelSignalSema(overlayLock_, 1);
            return true;
        }
        sceKernelSignalSema(overlayLock_, 1);
        sceKernelDelayThread(10000);
    }
    delete prepared;
    return false;
}
void PlaybackOsd::receiveOverlays() {
    if (overlayLock_ < 0 || sceKernelPollSema(overlayLock_, 1) < 0) return;
    auto* prepared = pending_;
    const bool comments = pendingComments_;
    pending_ = nullptr;
    if (overlayMessage_) {
        shownMessage_ = overlayMessage_;
        messageUntil_ = sceKernelGetSystemTimeWide() + 5000000;
        overlayMessage_ = 0;
    }
    sceKernelSignalSema(overlayLock_, 1);
    if (!prepared) return;
    // Previous GU list is synchronized before this function can run again.
    // All allocation, rasterization and font reads happened on the worker.
    if (comments) comments_.swap(prepared->comments_);
    else {
        subtitleMetadataMessage_ = prepared->subtitleMetadataMessage_;
        subtitles_.swap(prepared->subtitles_);
        subtitleGlyphs_.swap(prepared->subtitleGlyphs_);
        std::memcpy(atlas_, prepared->atlas_, sizeof(atlas_));
        std::memcpy(glyphs_, prepared->glyphs_, sizeof(glyphs_));
        count_ = prepared->count_;
        subtitleTrack_ = subtitleCue_ = -1;
        sceKernelDcacheWritebackRange(atlas_, sizeof(atlas_));
        sceKernelWaitSema(overlayLock_, 1, nullptr);
        metadataCount_ = static_cast<int>(subtitles_.size());
        sceKernelSignalSema(overlayLock_, 1);
    }
    delete prepared;
}
void PlaybackOsd::updateSettings(PspVideoSettings& settings) {
    if (overlayLock_ < 0) return;
    sceKernelWaitSema(overlayLock_, 1, nullptr);
    if (metadataCount_ >= 0) {
        settings.subtitle_count = metadataCount_;
        if (settings.subtitle_track > metadataCount_) settings.subtitle_track = 0;
    }
    requestedTrack_ = settings.subtitle_track;
    sceKernelSignalSema(overlayLock_, 1);
}
void PlaybackOsd::loadOverlays() {
    // PSP-1000 releases idle HTTP handles to leave room for decoder reference
    // frames. Release them only when this thread goes idle (or exits; the
    // destructor joins it), so back-to-back overlay requests reuse one
    // keep-alive connection instead of reconnecting during playback.
    struct IdleHttp {
        bool enabled, pending = false;
        void release() { if (pending) network_trim_idle_http(); pending = false; }
        ~IdleHttp() { release(); }
    } idleHttp{!overlayTransport_ && defaultPlaybackBufferFrames() == 2};
    HttpClient::Transport deviceTransport = [this, &idleHttp](const std::string& url, ErrorOperation op) {
        BiliHttpResponse response{};
        HttpResponse out;
        bili_http_get_response_cancel(url.c_str(), &response, 512 * 1024, &overlayStop_);
        if (response.text) { out.body = response.text; bili_http_free(response.text); }
        idleHttp.pending = idleHttp.enabled;
        if (response.failure) out.error = {ErrorDomain::Network,
            overlayStop_ ? ErrorKind::Cancelled : ErrorKind::HttpFailure, op, response.transport_code, response.status};
        return out;
    };
    HttpClient http(overlayTransport_ ? overlayTransport_ : deviceTransport);
    auto message = [this](int code) {
        sceKernelWaitSema(overlayLock_, 1, nullptr);
        overlayMessage_ = code;
        sceKernelSignalSema(overlayLock_, 1);
    };
    // This thread starts only after the first frame has reached the presenter.
    auto metadataResult = subtitleTracks(bvid_, cid_, aid_, http);
    if (overlayStop_) return;
    auto& tracks = metadataResult.value;
    auto* metadata = new PlaybackOsd(title_, preferences_, {}, tracks, false, tvOutMode_, tvAspect43_);
    if (!metadataResult) {
        metadata->subtitleMetadataMessage_ = metadataResult.error.kind == ErrorKind::LoginRequired ? 5 : 2;
        message(metadata->subtitleMetadataMessage_);
    }
    if (!publish(metadata, false)) return;
    auto response = http.get("https://api.bilibili.com/x/v1/dm/list.so?oid=" + std::to_string(cid_), ErrorOperation::Request, false);
    if (overlayStop_) return;
    if (response) {
        auto comments = parseDanmaku(response.value.body);
        std::string().swap(response.value.body);
        auto* prepared = new PlaybackOsd(title_, preferences_, comments, {}, false, tvOutMode_, tvAspect43_);
        if (!publish(prepared, true)) return;
    } else message(1);
    int loaded = 0;
    while (!overlayStop_) {
        sceKernelWaitSema(overlayLock_, 1, nullptr);
        const int selected = requestedTrack_;
        sceKernelSignalSema(overlayLock_, 1);
        if (selected > 0 && selected <= static_cast<int>(tracks.size()) && selected != loaded) {
            message(3);
            auto result = http.get(tracks[selected - 1].url, ErrorOperation::Request, false);
            if (overlayStop_) return;
            for (auto& track : tracks) track.cues.clear();
            if (result) tracks[selected - 1].cues = parseSubtitles(result.value.body);
            std::string().swap(result.value.body);
            loaded = selected;
            auto* prepared = new PlaybackOsd(title_, preferences_, {}, tracks, false, tvOutMode_, tvAspect43_);
            const bool failed = !result || prepared->subtitles_[selected - 1].cues.empty();
            if (!publish(prepared, false)) return;
            message(failed ? 2 : 4);
        } else {
            if (selected == 0) loaded = 0; // Off/on permits retry of a failed track.
            idleHttp.release();
            sceKernelDelayThread(50000);
        }
    }
}

void PlaybackOsd::cacheSubtitles(const std::vector<SubtitleTrack>& tracks) {
    std::set<uint32_t> points{'?'};
    for (const auto& track : tracks) {
        auto next = points;
        for (const auto& cue : track.cues) {
            for (size_t p = 0; p < cue.text.size() && next.size() <= 4096;)
                next.insert(bitmapNext(cue.text, p));
            if (next.size() > 4096) break;
        }
        if (subtitles_.size() == 3) break;
        if (next.size() > 4096) {
            subtitles_.push_back({track.label, {}, track.url});
            cache(track.label);
            continue;
        }
        points = std::move(next);
        subtitles_.push_back(track);
        cache(track.label);
    }
    subtitleGlyphs_.reserve(points.size());
    for (auto cp : points) {
        if (const auto* glyph = bitmapGlyph(cp, 16)) subtitleGlyphs_.push_back(*glyph);
    }
}
void PlaybackOsd::drawSubtitles(const PlaybackUiStatus& status) {
    const int track = status.settings.subtitle_track - 1;
    if (track < 0 || track >= static_cast<int>(subtitles_.size()) || status.buffering || !haveFrame_) return;
    const auto& cues = subtitles_[track].cues;
    const int cue = subtitleAt(cues, status.position_ms);
    if (cue < 0) return;
    const bool narrow = status.menu_open >= 2;
    if (track != subtitleTrack_ || cue != subtitleCue_ || narrow != subtitleNarrow_) {
        subtitleNarrow_ = narrow;
        subtitleTrack_ = track; subtitleCue_ = cue;
        std::memset(subtitlePixels_, 0, sizeof(subtitlePixels_));
        // Preloaded glyph copies keep disk/font-cache access out of presentation.
        const BitmapGlyph* lines[2][64]{};
        int counts[2]{}, widths[2]{}, row = 0;
        const auto& value = cues[cue].text;
        for (size_t p = 0; p < value.size();) {
            auto cp = bitmapNext(value, p);
            if (cp == '\n') { if (++row == 2) break; continue; }
            if (cp < 32) continue;
            auto glyph = std::lower_bound(subtitleGlyphs_.begin(), subtitleGlyphs_.end(), cp,
                [](const BitmapGlyph& g, uint32_t c) { return g.codepoint < c; });
            if (glyph == subtitleGlyphs_.end() || glyph->codepoint != cp) continue;
            const int advance = std::max(1, int(glyph->advance) - 1);
            if (widths[row] + advance > (narrow ? 240 : 432) || counts[row] == 64) { if (++row == 2) break; }
            lines[row][counts[row]++] = &*glyph;
            widths[row] += advance;
        }
        for (int row = 0; row < 2; ++row) {
            int x = ((narrow ? 264 : 480) - widths[row]) / 2;
            for (int i = 0; i < counts[row]; ++i) {
                const auto& g = *lines[row][i];
                for (int yy = 0; yy < g.height; ++yy) for (int xx = 0; xx < g.width; ++xx) {
                    const int from = yy * g.width + xx;
                    const unsigned a = g.alpha[from / 2] >> (from % 2 * 4) & 15;
                    const int to = (row * 22 + yy) * 512 + x + xx;
                    auto& pixel = subtitlePixels_[to / 2];
                    pixel |= a << (to % 2 * 4);
                }
                x += std::max(1, int(g.advance) - 1);
            }
        }
        sceKernelDcacheWritebackRange(subtitlePixels_, sizeof(subtitlePixels_));
    }
    const bool tv = tvOutMode_ > 0;
    const int marginBottom = tv ? 22 : 0;
    const int barY = screenH_ - marginBottom - 52;
    const int y = (status.controls_visible || status.seeking || status.menu_open)
        ? (barY - 54) : (screenH_ - marginBottom - 54);
    const int baseX = narrow ? (tv ? 114 : 0) : (screenW_ - 480) / 2;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuClutMode(GU_PSM_8888, 0, 15, 0);
    sceGuClutLoad(2, commentPalette_);
    sceGuTexMode(GU_PSM_T4, 0, 0, 0);
    sceGuTexImage(0, 512, 64, 512, subtitlePixels_);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    auto sprite = [&](int x, int top, unsigned color) {
        struct V { unsigned short u, v; short x, y, z; };
        auto* v = static_cast<V*>(sceGuGetMemory(2 * sizeof(V)));
        v[0] = {0, 0, static_cast<short>(x), static_cast<short>(top), 0};
        v[1] = {480, 44, static_cast<short>(x + 480), static_cast<short>(top + 44), 0};
        sceGuColor(color);
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, v);
    };
    sprite(baseX - 1, y, 0xff000000); sprite(baseX + 1, y, 0xff000000);
    sprite(baseX, y - 1, 0xff000000); sprite(baseX, y + 1, 0xff000000);
    sprite(baseX, y, 0xffffffff);
    sceGuClutMode(GU_PSM_8888, 0, 255, 0);
    sceGuClutLoad(32, palette_);
    sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    sceGuTexImage(0, 512, 256, 512, atlas_);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
}

void PlaybackOsd::cacheComments(const std::vector<DanmakuComment>& source) {
    // Fixed playback memory budget; distribute retained comments over the
    // source timeline instead of exhausting the budget at the beginning.
    const size_t count = std::min<size_t>(96, source.size());
    size_t used = 0;
    DanmakuLanes layouts[3];
    comments_.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& input = source[i * source.size() / count];
        Comment comment;
        comment.timeMs = input.timeMs; comment.mode = input.mode; comment.color = input.color;
        comment.width = std::min(448, bitmapMeasure(input.text, 16) + 4);
        comment.textureWidth = 32;
        while (comment.textureWidth < comment.width) comment.textureWidth *= 2;
        const size_t bytes = comment.textureWidth * 32 / 2;
        if (used + bytes > 768 * 1024) continue;
        bool visible = false;
        for (int d = 0; d < 3; ++d) {
            comment.lanes[d] = layouts[d].place(input.timeMs, comment.width, input.mode, 2 + d * 2);
            visible |= comment.lanes[d] >= 0;
        }
        if (!visible) continue;
        comment.pixels.reset(static_cast<unsigned char*>(memalign(16, bytes)));
        if (!comment.pixels) break;
        std::memset(comment.pixels.get(), 0, bytes);
        int x = 2;
        for (size_t at = 0; at < input.text.size();) {
            const auto* glyph = bitmapGlyph(bitmapNext(input.text, at), 16);
            if (!glyph) continue;
            if (x + glyph->advance > comment.width - 2) break;
            for (int yy = 0; yy < glyph->height && yy + 4 < 32; ++yy)
                for (int xx = 0; xx < glyph->width && x + xx < comment.width; ++xx) {
                    const int from = yy * glyph->width + xx;
                    unsigned alpha = (glyph->alpha[from / 2] >> ((from % 2) * 4)) & 15;
                    const int to = (yy + 4) * comment.textureWidth + x + xx;
                    unsigned char& packed = comment.pixels.get()[to / 2];
                    const int shift = (to % 2) * 4;
                    alpha = std::max(alpha, unsigned(packed >> shift & 15));
                    packed = (packed & ~(15 << shift)) | (alpha << shift);
                }
            x += glyph->advance;
        }
        sceKernelDcacheWritebackRange(comment.pixels.get(), bytes);
        used += bytes;
        comments_.push_back(std::move(comment));
    }
}
void PlaybackOsd::commentSprite(int x, int y, int width, unsigned color) {
    struct Vertex { unsigned short u, v; short x, y, z; };
    auto* vertices = static_cast<Vertex*>(sceGuGetMemory(2 * sizeof(Vertex)));
    vertices[0] = {0, 0, static_cast<short>(x), static_cast<short>(y), 0};
    vertices[1] = {static_cast<unsigned short>(width), 32, static_cast<short>(x + width), static_cast<short>(y + 32), 0};
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, vertices);
}
void PlaybackOsd::drawComments(const PlaybackUiStatus& status) {
    if (!status.settings.danmaku_enabled || status.buffering || !haveFrame_) return;
    const bool tv = tvOutMode_ > 0;
    const int topY = tv ? 46 : 36;
    const int stopY = screenH_ - ((status.settings.subtitle_track > 0 &&
        (status.controls_visible || status.seeking || status.buffering)) ? 112 : 82);
    const int pxPerSec = tv ? 90 : 60;
    const int lanePitch = tv ? 28 : 24;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuClutMode(GU_PSM_8888, 0, 15, 0);
    sceGuClutLoad(2, commentPalette_);
    sceGuTexMode(GU_PSM_T4, 0, 0, 0);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuScissor(0, topY, screenW_, stopY);
    const int density = std::clamp(status.settings.danmaku_density, 0, 2);
    const unsigned alpha = std::clamp(status.settings.danmaku_opacity, 0, 100) * 255u / 100u << 24;
    for (const auto& comment : comments_) {
        const int lane = comment.lanes[density];
        const int64_t elapsed = status.position_ms - comment.timeMs;
        const int64_t duration = comment.mode == 1 ? (screenW_ + comment.width) * 1000 / pxPerSec : 4000;
        if (lane < 0 || elapsed < 0 || elapsed >= duration) continue;
        const int x = comment.mode == 1
            ? screenW_ - static_cast<int>(elapsed * pxPerSec / 1000)
            : (screenW_ - comment.width) / 2;
        const int y = topY + lane * lanePitch;
        sceGuTexImage(0, comment.textureWidth, 32, comment.textureWidth, comment.pixels.get());
        commentSprite(x - 1, y, comment.width, alpha);
        commentSprite(x + 1, y, comment.width, alpha);
        commentSprite(x, y - 1, comment.width, alpha);
        commentSprite(x, y + 1, comment.width, alpha);
        const unsigned rgb = comment.color;
        commentSprite(x, y, comment.width, alpha | (rgb >> 16) | (rgb & 0xff00) | ((rgb & 255) << 16));
    }
    sceGuScissor(0, 0, screenW_, screenH_);
}
void PlaybackOsd::cache(const std::string& value) {
    for (size_t pos = 0; pos < value.size();) {
        uint32_t cp = bitmapNext(value, pos);
        bool exists = false;
        for (unsigned i = 0; i < count_; ++i) if (glyphs_[i].cp == cp) exists = true;
        if (exists || count_ == 300) continue;
        const auto* glyph = bitmapGlyph(cp, 16);
        if (!glyph || glyph->width > 20 || glyph->height > 20) continue;
        unsigned u = count_ % 25 * 20, v = count_ / 25 * 20;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(u), static_cast<unsigned short>(v),
                            glyph->width, glyph->height, glyph->advance};
        for (unsigned y = 0; y < glyph->height; ++y)
            for (unsigned x = 0; x < glyph->width; ++x) {
                unsigned pixel = y * glyph->width + x;
                atlas_[(v + y) * 512 + u + x] = ((glyph->alpha[pixel / 2] >> ((pixel % 2) * 4)) & 15) * 17;
            }
    }
}
void PlaybackOsd::rectangle(int x, int y, int w, int h, unsigned color) {
    struct Vertex { short x, y, z; };
    auto* vertices = static_cast<Vertex*>(sceGuGetMemory(2 * sizeof(Vertex)));
    vertices[0] = {static_cast<short>(x), static_cast<short>(y), 0};
    vertices[1] = {static_cast<short>(x + w), static_cast<short>(y + h), 0};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, vertices);
}
void PlaybackOsd::text(int x, int y, std::string_view value, unsigned color, int right, int size) {
    struct Vertex { unsigned short u, v; short x, y, z; };
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(color);
    for (size_t pos = 0; pos < value.size();) {
        const uint32_t cp = bitmapNext(value, pos);
        const Glyph* glyph = nullptr;
        for (unsigned i = 0; i < count_; ++i) if (glyphs_[i].cp == cp) { glyph = &glyphs_[i]; break; }
        if (!glyph) continue;
        const int advance = std::max(1, (glyph->advance * size + 8) / 16 - (size < 16 ? 1 : 0));
        if (x + advance > right) break;
        auto* vertices = static_cast<Vertex*>(sceGuGetMemory(2 * sizeof(Vertex)));
        vertices[0] = {glyph->u, glyph->v, static_cast<short>(x), static_cast<short>(y), 0};
        vertices[1] = {static_cast<unsigned short>(glyph->u + glyph->width), static_cast<unsigned short>(glyph->v + glyph->height),
                       static_cast<short>(x + (glyph->width * size + 8) / 16), static_cast<short>(y + (glyph->height * size + 8) / 16), 0};
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, vertices);
        x += advance;
    }
}
void PlaybackOsd::icon(int x, int y, unsigned id) {
    const char code[] = {char(0xef), char(0x80), char(0x80 + id), 0};
    text(x, y, code, 0xffffffff, x + 24);
}
void PlaybackOsd::gradient(int y, int height, unsigned topAlpha, unsigned bottomAlpha) {
    struct Vertex { unsigned color; short x, y, z; };
    auto* v = static_cast<Vertex*>(sceGuGetMemory(4 * sizeof(Vertex)));
    const short w = static_cast<short>(screenW_);
    v[0] = {topAlpha << 24, 0, static_cast<short>(y), 0};
    v[1] = {topAlpha << 24, w, static_cast<short>(y), 0};
    v[2] = {bottomAlpha << 24, 0, static_cast<short>(y + height), 0};
    v[3] = {bottomAlpha << 24, w, static_cast<short>(y + height), 0};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, nullptr, v);
}
int PlaybackOsd::draw(const void* pixels, PspVideoPixelFormat format, const PlaybackUiStatus& status) {
    const uint64_t now = sceKernelGetSystemTimeWide();
    receiveOverlays();
    if (!pixels && now - lastDraw_ < 14000) return 0;
    if (now - lastVolPoll_ >= 50000) {
        lastVolPoll_ = now;
        int muted = 0;
        const int vol = wiliSysGetVolume(&muted);
        if (vol >= 0 && vol <= 30) {
            if (lastVolume_ >= 0 && (vol != lastVolume_ || muted != lastMuted_))
                volumeUntil_ = now + 2000000;
            lastVolume_ = vol;
            lastMuted_ = muted;
        }
    }
    const bool volumeVisible = lastVolume_ >= 0 && volumeUntil_ && now < volumeUntil_;
    const bool visible = status.controls_visible || status.seeking || status.buffering || !haveFrame_;
    const bool hasOverlay = visible || volumeVisible || status.menu_open || status.paused ||
                            (shownMessage_ && now < messageUntil_) ||
                            (status.settings.danmaku_enabled && !comments_.empty()) ||
                            (status.settings.subtitle_track > 0 && !subtitles_.empty());
    if (!pixels && !hasOverlay && !lastHasOverlay_) return 0;
    const PspVideoYuvFrame* yuvFrame = nullptr;
    if (pixels) {
        // The previous GU list has completed before this clean page is reused.
        if (format == PSP_VIDEO_PIXEL_FORMAT_YUV420P) {
            yuvFrame = static_cast<const PspVideoYuvFrame*>(pixels);
        } else if (tvOutMode_ == 0 && pixels != vram(2 * frameBytes)) {
            // RGBA8888 from the PPSSPP sceMpeg backend (480x272 LCD only).
            int result = sceDmacMemcpy(vram(2 * frameBytes), pixels, frameBytes);
            if (result < 0) return result;
        }
        haveFrame_ = true;
        if (overlayThread_ >= 0 && !overlayStarted_) {
            PlaybackOsd* self = this;
            overlayStarted_ = sceKernelStartThread(overlayThread_, sizeof(self), &self) >= 0;
            if (!overlayStarted_) { sceKernelDeleteThread(overlayThread_); overlayThread_ = -1; }
        }
    }
    lastHasOverlay_ = hasOverlay;
    const bool tv = tvOutMode_ > 0;
    const bool interlaced = isInterlacedTvMode(tvOutMode_);
    // Wait until the previous NEXTFRAME swap has latched on VBlank before
    // drawing into the other display page, so the GE never overwrites the
    // live front buffer while the display is scanning it out. Interlaced
    // TV-out draws into an offscreen progressive buffer and waits for VBlank
    // right before copying fields into the single-buffered scanout buffer.
    if (!interlaced && hasFlipped_ && sceDisplayGetVcount() == lastFlipVcount_)
        sceDisplayWaitVblankStart();
    sceGuStart(GU_DIRECT, commands_);
    sceGuOffset(2048 - screenW_ / 2, 2048 - screenH_ / 2);
    sceGuViewport(2048, 2048, screenW_, screenH_);
    sceGuScissor(0, 0, screenW_, screenH_);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_ALPHA_TEST);

    if (tv) {
        const int aspectW = tvAspect43_ ? 4 : 16;
        const int aspectH = tvAspect43_ ? 3 : 9;
        const unsigned drawOffset = interlaced ? 0u : page_ * tvFrameBytes;
        sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(drawOffset), 768);
        const PspVideoYuvFrame* drawYuv = yuvFrame ? yuvFrame : (haveSavedYuv_ ? &savedYuvDesc_ : nullptr);
        if (drawYuv) {
            yuv_.draw(*drawYuv, 720, 480, 480, aspectW, aspectH);
        } else {
            rectangle(0, 0, 720, 480, 0xff000000u);
        }
    } else if (yuvFrame && !hasOverlay) {
        // Fast path: render YUV directly into the target display page and skip
        // the 480x272x4 VRAM page-2 copy when no overlays will touch it.
        sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(page_ * frameBytes), 512);
        yuv_.draw(*yuvFrame);
        cleanPage_ = page_;
    } else {
        if (yuvFrame) {
            // Convert into the clean video page in the same GU list; copy to page_ below.
            sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(2 * frameBytes), 512);
            yuv_.draw(*yuvFrame);
            sceGuTexSync();
            cleanPage_ = 2;
        }
        sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(page_ * frameBytes), 512);
        if (!yuvFrame && hasOverlay && cleanPage_ == page_) {
            // Preserve the clean video frame in page 2 before drawing overlays
            // onto page_; page_ already holds the clean frame, so no copy back.
            sceGuCopyImage(GU_PSM_8888, 0, 0, 480, 272, 512, vram(cleanPage_ * frameBytes),
                           0, 0, 512, vram(2 * frameBytes));
            sceGuTexSync();
            cleanPage_ = 2;
        } else if (cleanPage_ != page_) {
            sceGuCopyImage(GU_PSM_8888, 0, 0, 480, 272, 512, vram(cleanPage_ * frameBytes),
                           0, 0, 512, vram(page_ * frameBytes));
            sceGuTexSync();
        }
    }

    const int marginX = tv ? 36 : 16;
    const int marginTop = tv ? 22 : 12;
    const int marginBottom = tv ? 22 : 0;
    const int rightEdge = screenW_ - marginX;
    const int barY = screenH_ - marginBottom - 52;
    const int barW = screenW_ - 2 * marginX;

    if (hasOverlay) {
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    drawComments(status);
    sceGuClutMode(GU_PSM_8888, 0, 255, 0);
    sceGuClutLoad(32, palette_);
    sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    sceGuTexImage(0, 512, 256, 512, atlas_);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    constexpr unsigned white = 0xffffffff, muted = 0xffc8c3bf, pink = 0xff9972fb;
    if (visible) {
        gradient(0, tv ? 76 : 62, 175, 0);
        const int botGradH = tv ? 120 : 106;
        gradient(screenH_ - botGradH, botGradH, 0, 225);
        const int batX = rightEdge - 18;
        const int batY = marginTop + 4;
        text(marginX, marginTop, title_, white, batX - 50, 14);
        {
            ScePspDateTime localTime{};
            if (sceRtcGetCurrentClockLocalTime(&localTime) >= 0) {
                char clockText[16];
                std::snprintf(clockText, sizeof(clockText), "%02d:%02d", localTime.hour, localTime.minute);
                text(batX - 42, marginTop + 2, clockText, white, batX - 2, 12);
            }
            int percent = scePowerGetBatteryLifePercent();
            if (percent < 0 || percent > 100) percent = 100;
            const bool charging = scePowerIsBatteryCharging() > 0;
            const unsigned fillCol = charging ? 0xff7be888u : (percent <= 20 ? 0xff5252ffu : white);
            // Hollow 18x9 battery outline + 2x5 terminal nub, proportional fill bar inside.
            rectangle(batX, batY, 18, 1, white);
            rectangle(batX, batY + 8, 18, 1, white);
            rectangle(batX, batY + 1, 1, 7, white);
            rectangle(batX + 17, batY + 1, 1, 7, white);
            rectangle(batX + 18, batY + 2, 2, 5, white);
            const int fillW = std::clamp((percent * 14 + 50) / 100, 1, 14);
            rectangle(batX + 2, batY + 2, fillW, 5, fillCol);
        }
        const int64_t position = status.seeking ? status.preview_ms : status.position_ms;
        char elapsed[32], duration[32], times[72];
        timestamp(elapsed, sizeof(elapsed), position);
        if (status.duration_ms > 0) timestamp(duration, sizeof(duration), status.duration_ms);
        else std::snprintf(duration, sizeof(duration), "--:--");
        std::snprintf(times, sizeof(times), "%s / %s", elapsed, duration);
        rectangle(marginX, barY, barW, 2, 0xff777777);
        if (status.duration_ms > 0) {
            int progress = static_cast<int>(std::clamp<int64_t>(position, 0, status.duration_ms) * barW / status.duration_ms);
            rectangle(marginX, barY, progress, 2, pink);
            rectangle(marginX - 2 + progress, barY - 3, 5, 8, pink);
        }
        icon(marginX, barY + 16, status.paused ? 0 : 1);
        text(marginX + 30, barY + 19, times, white, marginX + 208, 12);
        auto speedText = [](int pct) -> const char* {
            switch (pct) {
                case 50: return "0.5x";
                case 75: return "0.75x";
                case 125: return "1.25x";
                case 150: return "1.5x";
                case 200: return "2.0x";
                default: return "1.0x";
            }
        };
#if BILI_EXTENDED_FEATURES
        const bool showSpeed = status.seekable != 0;
#else
        const bool showSpeed = false;
#endif
        if (showSpeed) {
            static constexpr int categories[4] = {1, 5, 4, 0};
            static constexpr int lcdXs[4] = {228, 288, 344, 412};
            static constexpr int tvXs[4] = {428, 492, 556, 628};
            const int* xs = tv ? tvXs : lcdXs;
            for (int i = 0; i < 4; ++i) {
                const int x = xs[i];
                const int category = categories[i];
                const bool focus = status.menu_open && (status.menu_row == category || (category == 1 && (status.menu_row == 2 || status.menu_row == 3)));
                const char* quality = status.settings.quality == 64 ? "720P" : status.settings.quality == 32 ? "480P" : "360P";
                std::string_view label = category == 0 ? std::string_view(quality)
                    : category == 5 ? std::string_view(speedText(status.settings.speed_pct))
                                    : std::string_view(menuLabels_[category]);
                const bool activeSpeed = category == 5 && status.settings.speed_pct != 0 && status.settings.speed_pct != 100;
                text(x, barY + 19, label, (focus || activeSpeed) ? pink : white, x + 58, 12);
                if (focus) rectangle(x, barY + 40, 28, 2, pink);
            }
        } else {
            const int categories[] = {1, 4, 0};
            const int baseX = tv ? 496 : 276;
            for (int i = 0; i < 3; ++i) {
                const int x = baseX + i * 64;
                const int category = categories[i];
                const bool focus = status.menu_open && (status.menu_row == category || (category == 1 && (status.menu_row == 2 || status.menu_row == 3)));
                const char* quality = status.settings.quality == 64 ? "720P" : status.settings.quality == 32 ? "480P" : "360P";
                text(x, barY + 19, category == 0 ? std::string_view(quality) : std::string_view(menuLabels_[category]), focus ? pink : white, x + 62, 12);
                if (focus) rectangle(x, barY + 40, 28, 2, pink);
            }
        }
        if (status.seeking || status.buffering) {
            const int boxX = (screenW_ - 164) / 2;
            const int boxY = (screenH_ - 46) / 2;
            rectangle(boxX, boxY, 164, 46, 0x99000000);
            text(boxX + 16, boxY + 4, status.buffering ? buffering_ : seeking_, white, boxX + 156, 12);
            text(boxX + 16, boxY + 24, times, white, boxX + 156, 12);
        }
    }
    if (!haveFrame_) text(marginX, screenH_ - marginBottom - 81, startupLabels_[status.startup_stage == PSP_VIDEO_STAGE_AUDIO_INIT ? 1 :
        status.startup_stage == PSP_VIDEO_STAGE_PLAY ? 2 : 0], white, rightEdge, 14);
    if (volumeVisible) {
        // Minimalist monochrome speaker + bar pill (top-center, below title when controls are visible).
        const int pillX = (screenW_ - 136) / 2;
        const int pillY = visible ? (marginTop + 32) : (marginTop + 4);
        const int pillW = 136, pillH = 22;
        rectangle(pillX, pillY, pillW, pillH, 0x99000000u);
        const bool isMuted = lastMuted_ > 0 || lastVolume_ == 0;
        const unsigned iconCol = isMuted ? muted : white;
        // Speaker body + cone
        rectangle(pillX + 10, pillY + 9, 3, 4, iconCol);
        rectangle(pillX + 13, pillY + 7, 2, 8, iconCol);
        rectangle(pillX + 15, pillY + 6, 2, 10, iconCol);
        if (isMuted) {
            // Small mute cross next to speaker
            rectangle(pillX + 19, pillY + 8, 2, 2, muted);
            rectangle(pillX + 23, pillY + 8, 2, 2, muted);
            rectangle(pillX + 21, pillY + 10, 2, 2, muted);
            rectangle(pillX + 19, pillY + 12, 2, 2, muted);
            rectangle(pillX + 23, pillY + 12, 2, 2, muted);
        } else {
            // Sound wave bars
            rectangle(pillX + 19, pillY + 9, 1, 4, white);
            if (lastVolume_ > 10) rectangle(pillX + 21, pillY + 7, 1, 8, white);
        }
        const int barX = pillX + 30, barVolY = pillY + 9, barVolW = 94, barH = 4;
        rectangle(barX, barVolY, barVolW, barH, 0x55ffffffu);
        if (!isMuted) {
            const int fillW = std::clamp((lastVolume_ * barVolW + 15) / 30, 1, barVolW);
            rectangle(barX, barVolY, fillW, barH, white);
        }
    }
    if (shownMessage_ && now < messageUntil_) text(marginX, marginTop + 27, overlayMessages_[shownMessage_], muted, rightEdge, 12);
    drawSubtitles(status);
    if (status.menu_open >= 2) {
        // Flat translucent list, with no rounded card or opaque selection tile.
        const int menuX = rightEdge - 190;
        const int menuY = barY - 162;
        rectangle(menuX, menuY, 190, 154, 0xc0000000);
        const bool danmakuMenu = status.menu_open == 2 && status.menu_row >= 1 && status.menu_row <= 3;
        const int labelIdx = danmakuMenu ? 1 : std::clamp(status.menu_row, 0, 5);
        text(menuX + 12, menuY + 8, menuLabels_[labelIdx], white, menuX + 174, 14);
        rectangle(menuX + 12, menuY + 33, 166, 1, 0x55ffffff);
        const int row = status.menu_row;
        const int count = danmakuMenu ? 3 : row == 0 ? status.settings.quality_count : row == 1 ? 2 : row == 4 ? static_cast<int>(subtitles_.size()) + 1 : row == 5 ? 6 : 3;
        const int itemY0 = menuY + (count > 4 ? 39 : 42);
        const int itemPitch = count > 4 ? 19 : 25;
        static constexpr const char* kSpeedLabels[6] = {"0.5x", "0.75x", "1.0x", "1.25x", "1.5x", "2.0x"};
        for (int i = 0; i < count; ++i) {
            bool selected;
            std::string_view label;
            char opacity[12];
            if (danmakuMenu) {
                selected = row == i + 1;
                label = i == 0 ? std::string_view(display_) : std::string_view(menuLabels_[i + 1]);
                const auto value = i == 0 ? std::string_view(status.settings.danmaku_enabled ? on_ : off_) :
                    i == 1 ? std::string_view(density_[status.settings.danmaku_density]) : std::string_view();
                if (i < 2) text(menuX + 114, itemY0 + i * itemPitch, value, muted, menuX + 165, 12);
                else {
                    std::snprintf(opacity, sizeof(opacity), "%d%%", status.settings.danmaku_opacity);
                    text(menuX + 114, itemY0 + i * itemPitch, opacity, muted, menuX + 165, 12);
                }
            } else if (row == 0) {
                // Display highest quality first; input still cycles through available streams.
                const int quality = status.settings.qualities[count - i - 1];
                selected = quality == status.quality_preview;
                label = qualityNames_[quality == 64 ? 2 : quality == 32 ? 1 : 0];
            } else if (row == 1) {
                selected = status.settings.danmaku_enabled == (i == 0);
                label = i == 0 ? on_ : off_;
            } else if (row == 2) {
                selected = status.menu_value == i;
                label = density_[i];
            } else if (row == 4) {
                selected = status.menu_value == i;
                label = i == 0 ? std::string_view(off_) : std::string_view(subtitles_[i - 1].label);
            } else if (row == 5) {
                selected = status.menu_value == i;
                label = kSpeedLabels[i];
            } else {
                const int value = 50 + 25 * i;
                selected = status.menu_value == i;
                std::snprintf(opacity, sizeof(opacity), "%d%%", value);
                label = opacity;
            }
            const int y = itemY0 + i * itemPitch;
            text(menuX + 12, y, label, selected ? pink : muted, menuX + (danmakuMenu ? 108 : 162), 13);
            if (selected) rectangle(menuX + 172, y + 7, 4, 4, pink);
        }
        if (row == 4 && subtitles_.empty()) {
            const int message = overlayThread_ >= 0 && metadataCount_ < 0 ? 3 : subtitleMetadataMessage_;
            text(menuX + 12, menuY + 74, message ? overlayMessages_[message] : noSubtitles_, muted, menuX + 174, 12);
        }
    }
    } // hasOverlay

    if (tv && yuvFrame) {
        // Overlap CPU YUV retention with GE execution so paused/OSD redraws have
        // the clean source frame without consuming a 3rd 1.47 MiB VRAM page.
        saveYuvFrame(*yuvFrame);
    }
    sceGuFinish();
    sceGuSync(0, 0);
    if (interlaced) {
        // The 720x503 interlaced scanout buffer is single-buffered in 4 MiB
        // EDRAM; wait for VBlank before splitting odd/even fields into it so
        // the EDRAM copy completes before active scanout begins.
        sceDisplayWaitVblankStart();
        sceGuStart(GU_DIRECT, commands_);
        sceGuCopyImage(GU_PSM_8888, 0, 0, 720, 240, 768 * 2,
                       vram(768 * 4), 0, 0, 768, vram(tvFrameBytes));
        sceGuCopyImage(GU_PSM_8888, 0, 0, 720, 240, 768 * 2,
                       vram(0), 0, 0, 768, vram(tvFrameBytes + 768 * 262 * 4));
        sceGuFinish();
        sceGuSync(0, 0);
        if (!hasFlipped_) {
            sceDisplaySetFrameBuf(vram(tvFrameBytes), 768,
                                  PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        }
    } else if (tv) {
        sceDisplaySetFrameBuf(vram(page_ * tvFrameBytes), 768,
                              PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        page_ ^= 1;
    } else {
        sceDisplaySetFrameBuf(vram(page_ * frameBytes), 512,
                              PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        page_ ^= 1;
    }
    lastFlipVcount_ = sceDisplayGetVcount();
    hasFlipped_ = true;
    lastDraw_ = sceKernelGetSystemTimeWide();
    return 0;
}
}
