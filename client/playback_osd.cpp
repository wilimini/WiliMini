#include "playback_osd.hpp"
#include "detail_layout.hpp"
#include "button_icons.hpp"
#include "bitmap_font.hpp"
#include "cover_cache.hpp"
#include "services/network.hpp"
#include "bilibili.h"
#include "wili_sys.h"
#include "assets/player_icons.generated.hpp"
#include "assets/detail_icons.generated.hpp"
#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <set>
#include <nlohmann/json.hpp>
#include <pspdisplay.h>
#include <malloc.h>
#include <pspdmac.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <psppower.h>
#include <psprtc.h>

extern "C" {
#include <jpeglib.h>
}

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
PlaybackOsd::PlaybackOsd(const std::string& title, const Preferences& preferences, const std::vector<DanmakuComment>& comments, const std::vector<SubtitleTrack>& subtitles, bool initializeDisplay, int tvOutMode, bool tvAspect43, const DetailMiniInfo& miniInfo)
    : preferences_(preferences),
      tvOutMode_(tvOutMode),
      tvAspect43_(tvAspect43),
      screenW_(tvOutMode > 0 ? 720 : 480),
      screenH_(tvOutMode > 0 ? 480 : 272),
      miniInfo_(miniInfo),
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
        glyphs_[count_++] = {0xf000 + i, static_cast<unsigned short>(u), 0, 20, 20, 20, 16};
        ++count16_;
        for (unsigned y = 0; y < 20; ++y)
            std::memcpy(atlas_ + y * 512 + u, player_icons::alpha[i] + y * 20, 20);
    }
    qualityNames_[0] = en ? "360P" : "360P 流畅";
    qualityNames_[1] = en ? "480P" : "480P 清晰";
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
    if (miniInfo_.enabled) {
        cacheButtonAndActionIcons();
        cache14("合集简介评论推荐0123456789+ ");
        cache14(title_);
        cache12("0123456789:/-. ()[]合集操作互动详情评论相关推荐暂无全屏播放暂停继续选择返回播放器正在连接视频源准备音频缓冲首帧…主稍后已赞币收藏简介音乐加载置顶回复查看全部展开收起切页大窗下翻滚动选放大三连共条打开长按一键成功请先登录取消失败万亿点投");
        cache12(title_);
        cache12(miniInfo_.author);
        cache12(miniInfo_.stats);
        cache12(miniInfo_.likeText);
        cache12(miniInfo_.coinText);
        cache12(miniInfo_.favText);
        cache12(miniInfo_.detailStats);
        cache12(miniInfo_.description);
        for (const auto& rel : miniInfo_.related) {
            cache12(rel.title);
            cache12(rel.author);
            cache12(rel.duration);
            cache12(rel.views);
            cache12(rel.rcmdReason);
        }
        if (initializeDisplay) loadCachedMiniCovers();
    }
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
    presenter_ = {this, [](void* opaque, const void* pixels, PspVideoPixelFormat format,
                           const PspVideoStatus* status) {
        return static_cast<PlaybackOsd*>(opaque)->draw(pixels, format, *status);
    }, [](void* opaque, PspVideoSettings* settings) {
        static_cast<PlaybackOsd*>(opaque)->updateSettings(*settings);
    }, [](void* opaque) {
        return __atomic_load_n(&static_cast<PlaybackOsd*>(opaque)->miniCommentCountAtomic_, __ATOMIC_ACQUIRE);
    }};
}
PlaybackOsd::~PlaybackOsd() {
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
    std::vector<MiniCommentEntry> incomingComments;
    std::vector<StagedGlyph12> incomingGlyphs;
    int incomingState = 0;
    bool incomingAppend = false;
    const bool haveMiniComments = miniCommentsPending_;
    if (haveMiniComments) {
        incomingComments.swap(stagedMiniComments_);
        incomingGlyphs.swap(stagedMiniGlyphs_);
        incomingState = stagedMiniCommentsState_;
        incomingAppend = stagedMiniCommentsAppend_;
        miniCommentsPending_ = false;
    }
    sceKernelSignalSema(overlayLock_, 1);
    if (haveMiniComments) {
        if (incomingAppend) {
            for (auto& c : incomingComments) {
                if (miniComments_.size() < 48) miniComments_.push_back(std::move(c));
            }
        } else {
            miniComments_.swap(incomingComments);
        }
        miniCommentsState_ = incomingState;
        __atomic_store_n(&miniCommentCountAtomic_, static_cast<int>(miniComments_.size()), __ATOMIC_RELEASE);
        applyStagedGlyphs12(incomingGlyphs);
    }
    if (!prepared) return;
    if (comments) comments_.swap(prepared->comments_);
    else {
        subtitleMetadataMessage_ = prepared->subtitleMetadataMessage_;
        subtitles_.swap(prepared->subtitles_);
        subtitleGlyphs_.swap(prepared->subtitleGlyphs_);
        std::memcpy(atlas_, prepared->atlas_, 512u * kGlyph14BaseY);
        Glyph kept[kMaxGlyphs];
        unsigned keptCount = 0, kept16 = 0;
        for (unsigned i = 0; i < prepared->count_ && keptCount < kMaxGlyphs; ++i) {
            if (prepared->glyphs_[i].fontSize == 16) {
                kept[keptCount++] = prepared->glyphs_[i];
                ++kept16;
            }
        }
        for (unsigned i = 0; i < count_ && keptCount < kMaxGlyphs; ++i) {
            if (glyphs_[i].fontSize != 16) kept[keptCount++] = glyphs_[i];
        }
        std::memcpy(glyphs_, kept, keptCount * sizeof(Glyph));
        count_ = keptCount;
        count16_ = kept16;
        subtitleTrack_ = subtitleCue_ = -1;
        sceKernelDcacheWritebackRange(atlas_, 512u * kGlyph14BaseY);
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
    } idleHttp{!overlayTransport_ && defaultPlaybackBufferFrames() <= 4};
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
    // First, populate live video relation, live comments & missing related covers
    // while keeping RAM lean, then wait for fullscreen before fetching danmaku & subtitles.
    if (miniInfo_.enabled) {
        fetchVideoRelation(http);
        if (!overlayStop_) fetchMiniComments(http, 0, false);
        if (!overlayStop_) fetchMissingMiniCovers();
        while (!overlayStop_ && !fullscreenEntered_) {
            const int likeCmd = __atomic_exchange_n(&pendingLikeCmd_, 0, __ATOMIC_ACQ_REL);
            if (likeCmd != 0) {
                executeMiniLikeAction(likeCmd, http);
            } else if (__atomic_exchange_n(&wantMoreComments_, 0, __ATOMIC_ACQ_REL) &&
                !commentEnd_ && commentNextCursor_ > 0) {
                fetchMiniComments(http, commentNextCursor_, true);
            } else {
                idleHttp.release();
                sceKernelDelayThread(50000);
            }
        }
        if (overlayStop_) return;
    }
    // This thread starts only after the first frame has reached the presenter.
    auto metadataResult = subtitleTracks(bvid_, cid_, aid_, http);
    if (overlayStop_) return;
    auto& tracks = metadataResult.value;
    auto* metadata = new PlaybackOsd(title_, preferences_, {}, tracks, false, tvOutMode_, tvAspect43_, miniInfo_);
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
void PlaybackOsd::drawSubtitles(const PspVideoStatus& status) {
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
    sceGuTexImage(0, 512, kAtlasH, 512, atlas_);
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
void PlaybackOsd::drawComments(const PspVideoStatus& status) {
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
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 16) { exists = true; break; }
        if (exists || count_ >= kMaxGlyphs || count16_ >= kMaxGlyphs16) continue;
        const auto* glyph = bitmapGlyph(cp, 16);
        if (!glyph || glyph->width > 18 || glyph->height > 20) continue;
        unsigned u = 0, v = 0;
        if (count16_ < 25u) {
            u = 80u + (count16_ - 4u) * 18u;
            v = 0u;
        } else {
            const unsigned idx = count16_ - 25u;
            u = (idx % 28u) * 18u;
            v = (1u + idx / 28u) * 20u;
        }
        if (v + 20u > kGlyph14BaseY) continue;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(u), static_cast<unsigned short>(v),
                            glyph->width, glyph->height, glyph->advance, 16};
        ++count16_;
        for (unsigned y = 0; y < glyph->height; ++y)
            for (unsigned x = 0; x < glyph->width; ++x) {
                unsigned pixel = y * glyph->width + x;
                atlas_[(v + y) * 512 + u + x] = ((glyph->alpha[pixel / 2] >> ((pixel % 2) * 4)) & 15) * 17;
            }
    }
}
void PlaybackOsd::cache14(const std::string& value) {
    for (size_t pos = 0; pos < value.size();) {
        uint32_t cp = bitmapNext(value, pos);
        bool exists = false;
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 14) { exists = true; break; }
        if (exists || count_ >= kMaxGlyphs || count14_ >= kMaxGlyphs14) continue;
        const auto* glyph = bitmapGlyph(cp, 14);
        if (!glyph || glyph->width > 16 || glyph->height > 18) continue;
        const unsigned u = (count14_ % 32u) * 16u;
        const unsigned v = kGlyph14BaseY + (count14_ / 32u) * 18u;
        if (u + 16u > 512u || v + 18u > kIconBandY) continue;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(u), static_cast<unsigned short>(v),
                            glyph->width, glyph->height, glyph->advance, 14};
        ++count14_;
        for (unsigned y = 0; y < glyph->height; ++y)
            for (unsigned x = 0; x < glyph->width; ++x) {
                unsigned pixel = y * glyph->width + x;
                atlas_[(v + y) * 512 + u + x] = ((glyph->alpha[pixel / 2] >> ((pixel % 2) * 4)) & 15) * 17;
            }
    }
}
void PlaybackOsd::cache12(const std::string& value) {
    for (size_t pos = 0; pos < value.size();) {
        uint32_t cp = bitmapNext(value, pos);
        bool exists = false;
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 12) { exists = true; break; }
        if (exists || count_ >= kMaxGlyphs || count12_ >= kMaxGlyphs12) continue;
        const auto* glyph = bitmapGlyph(cp, 12);
        if (!glyph || glyph->width > 14 || glyph->height > 16) continue;
        const unsigned u = (count12_ % 36u) * 14u;
        const unsigned v = kGlyph12BaseY + (count12_ / 36u) * 16u;
        if (v + 16u > kAtlasH) continue;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(u), static_cast<unsigned short>(v),
                            glyph->width, glyph->height, glyph->advance, 12};
        ++count12_;
        for (unsigned y = 0; y < glyph->height; ++y)
            for (unsigned x = 0; x < glyph->width; ++x) {
                unsigned pixel = y * glyph->width + x;
                atlas_[(v + y) * 512 + u + x] = ((glyph->alpha[pixel / 2] >> ((pixel % 2) * 4)) & 15) * 17;
            }
    }
}
void PlaybackOsd::cacheButtonAndActionIcons() {
    namespace dl = pspapp::detail_layout;
    static constexpr uint32_t kBtnCps[] = {
        0xE000, 0xE001, 0xE002, 0xE003,
        0xE010, 0xE011, 0xE012, 0xE013, 0xE014, 0xE015,
        0xE020, 0xE021, 0xE022, 0xE023
    };
    const auto* labelFont = bitmapLabelFont();
    static uint8_t iconBuf[pspapp::kButtonIconMaxWidth * pspapp::kButtonIconMaxHeight];
    unsigned curX = 0;
    const unsigned btnY = kIconBandY;
    for (uint32_t cp : kBtnCps) {
        if (count_ >= kMaxGlyphs) break;
        const int w = bitmapIconWidth(cp, 12);
        const int h = pspapp::buttonIconHeight(12);
        if (w <= 0 || h <= 0 || curX + static_cast<unsigned>(w) > 512u) continue;
        if (!pspapp::renderButtonIcon(cp, 12, iconBuf, labelFont)) continue;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(curX), static_cast<unsigned short>(btnY),
                            static_cast<unsigned char>(w), static_cast<unsigned char>(h),
                            static_cast<unsigned char>(w + 2), 12};
        for (int y = 0; y < h; ++y) {
            std::memcpy(atlas_ + (btnY + static_cast<unsigned>(y)) * 512u + curX,
                        iconBuf + static_cast<size_t>(y) * static_cast<size_t>(w),
                        static_cast<size_t>(w));
        }
        curX += static_cast<unsigned>(w) + 2u;
    }

    const unsigned actY = kIconBandY + 18u;
    // Official wiliwili/Bilibili 14x14 monochrome icons (Like, Coin, Collection).
    const uint32_t detailCps[3] = {dl::kIconLike, dl::kIconCoin, dl::kIconFav};
    for (unsigned slot = 0; slot < 3 && count_ < kMaxGlyphs; ++slot) {
        const unsigned u = slot * 16u;
        glyphs_[count_++] = {detailCps[slot], static_cast<unsigned short>(u), static_cast<unsigned short>(actY),
                            detail_icons::kSize, detail_icons::kSize, 16, 12};
        for (int y = 0; y < detail_icons::kSize; ++y) {
            std::memcpy(atlas_ + (actY + static_cast<unsigned>(y)) * 512u + u,
                        detail_icons::alpha[slot] + y * detail_icons::kSize,
                        static_cast<size_t>(detail_icons::kSize));
        }
    }
    auto putIcon14 = [&](uint32_t cp, unsigned slot, auto evalAlpha) {
        if (count_ >= kMaxGlyphs) return;
        const unsigned u = slot * 16u;
        glyphs_[count_++] = {cp, static_cast<unsigned short>(u), static_cast<unsigned short>(actY),
                            14, 14, 16, 12};
        for (int y = 0; y < 14; ++y) {
            for (int x = 0; x < 14; ++x) {
                float a = evalAlpha(x + 0.5f, y + 0.5f);
                a = a < 0.f ? 0.f : (a > 1.f ? 1.f : a);
                atlas_[(actY + static_cast<unsigned>(y)) * 512u + u + static_cast<unsigned>(x)] =
                    static_cast<unsigned char>(a * 255.f + 0.5f);
            }
        }
    };
    auto segDist = [](float px, float py, float ax, float ay, float bx, float by) -> float {
        const float vx = bx - ax, vy = by - ay;
        const float wx = px - ax, wy = py - ay;
        const float len2 = vx * vx + vy * vy;
        float t = len2 > 0.f ? (wx * vx + wy * vy) / len2 : 0.f;
        t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
        const float dx = px - (ax + vx * t), dy = py - (ay + vy * t);
        return std::sqrt(dx * dx + dy * dy);
    };
    putIcon14(dl::kIconMusic, 3, [&](float x, float y) -> float {
        auto head = [&](float cx, float cy) {
            const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
            return std::clamp(2.0f - d, 0.f, 1.f);
        };
        float a = std::max(head(4.0f, 10.6f), head(10.2f, 9.6f));
        if (x >= 5.0f && x <= 6.2f && y >= 3.0f && y <= 10.6f) a = 1.f;
        if (x >= 11.2f && x <= 12.4f && y >= 2.0f && y <= 9.6f) a = 1.f;
        float beam = segDist(x, y, 5.4f, 3.3f, 11.8f, 2.3f);
        if (beam < 1.15f) a = std::max(a, std::min(1.f, (1.15f - beam) * 1.6f));
        return a;
    });
    putIcon14(dl::kIconFull, 4, [&](float x, float y) -> float {
        const bool lx = x >= 2.0f && x <= 3.3f, rx = x >= 10.7f && x <= 12.0f;
        const bool ty = y >= 2.0f && y <= 3.3f, by = y >= 10.7f && y <= 12.0f;
        const bool topSpan = (x >= 2.0f && x <= 5.5f) || (x >= 8.5f && x <= 12.0f);
        const bool sideSpan = (y >= 2.0f && y <= 5.5f) || (y >= 8.5f && y <= 12.0f);
        return ((ty || by) && topSpan) || ((lx || rx) && sideSpan) ? 1.f : 0.f;
    });

    constexpr int r = 4;
    for (int corner = 0; corner < 4; ++corner) {
        const float cx = (corner & 1) ? 0.f : static_cast<float>(r);
        const float cy = (corner & 2) ? 0.f : static_cast<float>(r);
        const unsigned u0 = kCornerMaskU + static_cast<unsigned>(corner) * 4u;
        for (int py = 0; py < r; ++py) {
            for (int px = 0; px < r; ++px) {
                const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
                float inside = static_cast<float>(r) - std::sqrt(dx * dx + dy * dy) + 0.5f;
                inside = inside < 0.f ? 0.f : (inside > 1.f ? 1.f : inside);
                atlas_[(kCornerMaskV + static_cast<unsigned>(py)) * 512u + u0 + static_cast<unsigned>(px)] =
                    static_cast<unsigned char>(inside * 255.f + 0.5f);
            }
        }
    }
}
void PlaybackOsd::bindAtlas() {
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuClutMode(GU_PSM_8888, 0, 255, 0);
    sceGuClutLoad(32, palette_);
    sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    sceGuTexImage(0, 512, kAtlasH, 512, atlas_);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
}
void PlaybackOsd::fillRounded(int x, int y, int w, int h, int r, unsigned color) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    if (r < 2) { rectangle(x, y, w, h, color); return; }
    rectangle(x + r, y, w - 2 * r, h, color);
    rectangle(x, y + r, r, h - 2 * r, color);
    rectangle(x + w - r, y + r, r, h - 2 * r, color);
    struct V { unsigned short u, v; short x, y, z; };
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(color);
    const int xs[4] = {x, x + w - r, x, x + w - r};
    const int ys[4] = {y, y, y + h - r, y + h - r};
    auto* v = static_cast<V*>(sceGuGetMemory(8 * sizeof(V)));
    for (int c = 0; c < 4; ++c) {
        const unsigned short u0 = static_cast<unsigned short>(kCornerMaskU + c * 4);
        const unsigned short v0 = static_cast<unsigned short>(kCornerMaskV);
        v[c * 2] = {u0, v0, static_cast<short>(xs[c]), static_cast<short>(ys[c]), 0};
        v[c * 2 + 1] = {static_cast<unsigned short>(u0 + 4), static_cast<unsigned short>(v0 + 4),
                        static_cast<short>(xs[c] + r), static_cast<short>(ys[c] + r), 0};
    }
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 8, nullptr, v);
}
void PlaybackOsd::drawMaterialShadowDown(int x, int y, int w, unsigned shadowStrong, unsigned shadow, bool suppress) {
    if (suppress) return;
    rectangle(x, y, w, 1, shadowStrong);
    rectangle(x, y + 1, w, 1, shadow);
    rectangle(x, y + 2, w, 1, (shadow & 0x00ffffffu) | (((shadow >> 24) / 3) << 24));
}
void PlaybackOsd::drawMaterialCard(int x, int y, int w, int h, bool selected, unsigned panel, unsigned selectFill,
                                   unsigned outline, unsigned shadow, unsigned shadowStrong, int r, bool hig) {
    if (hig) {
        fillRounded(x, y, w, h, r, outline);
        fillRounded(x + 1, y + 1, w - 2, h - 2, std::max(2, r - 1), selected ? selectFill : panel);
        return;
    }
    if (selected) {
        fillRounded(x - 1, y + 2, w + 2, h + 3, r, shadow);
        fillRounded(x, y + 1, w, h + 2, r, shadowStrong);
        fillRounded(x, y, w, h, r, selectFill);
    } else {
        fillRounded(x, y + 1, w, h, r, shadow);
        fillRounded(x, y, w, h, r, panel);
    }
}
int PlaybackOsd::measureNative(std::string_view value, int fontSize) const {
    int total = 0;
    for (size_t pos = 0; pos < value.size();) {
        const uint32_t cp = bitmapNext(value, pos);
        for (unsigned i = 0; i < count_; ++i) {
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == fontSize) { total += glyphs_[i].advance; break; }
        }
    }
    return total;
}
void PlaybackOsd::textNative(int x, int y, std::string_view value, unsigned color, int right, int fontSize) {
    struct Vertex { unsigned short u, v; short x, y, z; };
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(color);
    for (size_t pos = 0; pos < value.size();) {
        const uint32_t cp = bitmapNext(value, pos);
        const Glyph* glyph = nullptr;
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == fontSize) { glyph = &glyphs_[i]; break; }
        if (!glyph) continue;
        if (x + glyph->advance > right) break;
        auto* vertices = static_cast<Vertex*>(sceGuGetMemory(2 * sizeof(Vertex)));
        vertices[0] = {glyph->u, glyph->v, static_cast<short>(x), static_cast<short>(y), 0};
        vertices[1] = {static_cast<unsigned short>(glyph->u + glyph->width),
                       static_cast<unsigned short>(glyph->v + glyph->height),
                       static_cast<short>(x + glyph->width),
                       static_cast<short>(y + glyph->height), 0};
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, vertices);
        x += glyph->advance;
    }
}
void PlaybackOsd::wrappedText14(int x, int y, std::string_view value, unsigned color, int maxWidth, int maxLines, int lineHeight) {
    int drawn = 0;
    size_t pos = 0;
    while (pos < value.size() && drawn < maxLines) {
        size_t lineStart = pos;
        int w = 0;
        while (pos < value.size()) {
            const size_t nextStart = pos;
            const uint32_t cp = bitmapNext(value, pos);
            if (cp == '\n') break;
            int adv = 0;
            for (unsigned i = 0; i < count_; ++i)
                if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 14) { adv = glyphs_[i].advance; break; }
            if (w + adv > maxWidth && nextStart > lineStart) { pos = nextStart; break; }
            w += adv;
        }
        textNative(x, y + drawn * lineHeight, value.substr(lineStart, pos - lineStart), color, x + maxWidth, 14);
        ++drawn;
    }
}
void PlaybackOsd::wrappedText12(int x, int y, std::string_view value, unsigned color, int maxWidth, int maxLines, int lineHeight, int skipLines) {
    int line = 0, drawn = 0;
    size_t pos = 0;
    while (pos < value.size() && drawn < maxLines) {
        size_t lineStart = pos;
        int w = 0;
        while (pos < value.size()) {
            const size_t nextStart = pos;
            const uint32_t cp = bitmapNext(value, pos);
            if (cp == '\n') break;
            int adv = 0;
            for (unsigned i = 0; i < count_; ++i)
                if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 12) { adv = glyphs_[i].advance; break; }
            if (w + adv > maxWidth && nextStart > lineStart) { pos = nextStart; break; }
            w += adv;
        }
        if (line >= skipLines) {
            textNative(x, y + drawn * lineHeight, value.substr(lineStart, pos - lineStart), color, x + maxWidth, 12);
            ++drawn;
        }
        ++line;
    }
}
namespace {
struct MiniJpegErr { jpeg_error_mgr base; jmp_buf jump; };
void miniJpegFail(j_common_ptr ctx) { longjmp(reinterpret_cast<MiniJpegErr*>(ctx->err)->jump, 1); }
}
bool PlaybackOsd::decodeMiniCover(int slotIdx, int relIdx, const uint8_t* data, size_t size) {
    namespace dl = pspapp::detail_layout;
    if (slotIdx < 0 || slotIdx >= kMiniCoverSlots || !data || size < 64) return false;
    constexpr int dstW = dl::kRelCovW, dstH = dl::kRelCovH, texW = 128, texH = 64;
    const size_t bytes = static_cast<size_t>(texW) * texH * sizeof(uint16_t);
    uint16_t* dst = static_cast<uint16_t*>(memalign(16, bytes));
    if (!dst) return false;
    std::memset(dst, 0, bytes);
    jpeg_decompress_struct dec{};
    MiniJpegErr err{};
    dec.err = jpeg_std_error(&err.base);
    err.base.error_exit = miniJpegFail;
    if (setjmp(err.jump)) { jpeg_destroy_decompress(&dec); std::free(dst); return false; }
    jpeg_create_decompress(&dec);
    jpeg_mem_src(&dec, data, static_cast<unsigned long>(size));
    if (jpeg_read_header(&dec, TRUE) != JPEG_HEADER_OK) { jpeg_destroy_decompress(&dec); std::free(dst); return false; }
    dec.out_color_space = JCS_RGB;
    dec.dct_method = JDCT_FASTEST;
    dec.scale_num = 1;
    dec.scale_denom = (dec.image_width >= static_cast<unsigned>(dstW * 4) && dec.image_height >= static_cast<unsigned>(dstH * 4)) ? 4
                    : (dec.image_width >= static_cast<unsigned>(dstW * 2) && dec.image_height >= static_cast<unsigned>(dstH * 2)) ? 2 : 1;
    jpeg_start_decompress(&dec);
    const int srcW = static_cast<int>(dec.output_width), srcH = static_cast<int>(dec.output_height), comp = dec.output_components;
    if (srcW <= 0 || srcH <= 0 || comp < 3) { jpeg_destroy_decompress(&dec); std::free(dst); return false; }
    std::vector<uint8_t> rowBuf(static_cast<size_t>(srcW) * comp);
    int dstY = 0;
    while (static_cast<int>(dec.output_scanline) < srcH) {
        JSAMPROW rowPtr = rowBuf.data();
        const int srcY = static_cast<int>(dec.output_scanline);
        jpeg_read_scanlines(&dec, &rowPtr, 1);
        while (dstY < dstH && (dstY * srcH / dstH) == srcY) {
            uint16_t* outRow = dst + static_cast<size_t>(dstY) * texW;
            for (int x = 0; x < dstW; ++x) {
                const uint8_t* p = rowBuf.data() + static_cast<size_t>(x * srcW / dstW) * comp;
                outRow[x] = static_cast<uint16_t>(((p[2] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[0] >> 3));
            }
            ++dstY;
        }
    }
    jpeg_finish_decompress(&dec);
    jpeg_destroy_decompress(&dec);
    sceKernelDcacheWritebackRange(dst, static_cast<unsigned>(bytes));
    miniCovers_[slotIdx].pixels.reset(dst);
    miniCovers_[slotIdx].relatedIndex = relIdx;
    __atomic_store_n(&miniCovers_[slotIdx].ready, 1, __ATOMIC_RELEASE);
    return true;
}
void PlaybackOsd::loadCachedMiniCovers() {
    const int limit = std::min<int>(kMiniCoverSlots, static_cast<int>(miniInfo_.related.size()));
    for (int i = 0; i < limit; ++i) {
        const auto& bvid = miniInfo_.related[static_cast<size_t>(i)].bvid;
        if (bvid.empty()) continue;
        std::shared_ptr<const std::vector<uint8_t>> jpeg;
        if (pspapp::coverCacheGet(bvid, jpeg) && jpeg && !jpeg->empty())
            decodeMiniCover(i, i, jpeg->data(), jpeg->size());
    }
}
void PlaybackOsd::fetchMissingMiniCovers() {
    const int limit = std::min<int>(kMiniCoverSlots, static_cast<int>(miniInfo_.related.size()));
    for (int i = 0; i < limit && !overlayStop_; ++i) {
        if (__atomic_load_n(&miniCovers_[i].ready, __ATOMIC_ACQUIRE)) continue;
        const auto& rel = miniInfo_.related[static_cast<size_t>(i)];
        if (rel.bvid.empty() || rel.picture.empty()) continue;
        std::shared_ptr<const std::vector<uint8_t>> cached;
        if (pspapp::coverCacheGet(rel.bvid, cached) && cached && !cached->empty()) {
            decodeMiniCover(i, i, cached->data(), cached->size());
            continue;
        }
        BiliHttpResponse resp{};
        bili_http_get_response_cancel(rel.picture.c_str(), &resp, 96 * 1024, &overlayStop_);
        if (resp.text && resp.body_bytes >= 64 && !resp.failure && !overlayStop_) {
            const auto* bytes = reinterpret_cast<const uint8_t*>(resp.text);
            decodeMiniCover(i, i, bytes, resp.body_bytes);
            std::vector<uint8_t> copy(bytes, bytes + resp.body_bytes);
            pspapp::coverCachePut(rel.bvid, std::move(copy));
        }
        if (resp.text) bili_http_free(resp.text);
    }
}
void PlaybackOsd::applyStagedGlyphs12(const std::vector<StagedGlyph12>& staged) {
    if (staged.empty()) return;
    bool touched = false;
    for (const auto& sg : staged) {
        bool exists = false;
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == sg.cp && glyphs_[i].fontSize == 12) { exists = true; break; }
        if (exists || count_ >= kMaxGlyphs || count12_ >= kMaxGlyphs12) continue;
        const unsigned u = (count12_ % 36u) * 14u;
        const unsigned v = kGlyph12BaseY + (count12_ / 36u) * 16u;
        if (v + 16u > kAtlasH) break;
        glyphs_[count_++] = {sg.cp, static_cast<unsigned short>(u), static_cast<unsigned short>(v),
                            sg.width, sg.height, sg.advance, 12};
        ++count12_;
        for (unsigned y = 0; y < sg.height; ++y)
            std::memcpy(atlas_ + (v + y) * 512 + u, sg.pixels + y * 14, sg.width);
        touched = true;
    }
    if (touched) sceKernelDcacheWritebackRange(atlas_ + 512u * kGlyph12BaseY, 512u * (kAtlasH - kGlyph12BaseY));
}
void PlaybackOsd::fetchVideoRelation(HttpClient& http) {
    if (aid_ == 0 || overlayStop_) return;
    auto resp = http.get("https://api.bilibili.com/x/web-interface/archive/relation?aid=" + std::to_string(aid_),
                         ErrorOperation::Request, false);
    if (!resp || overlayStop_) return;
    const auto doc = nlohmann::json::parse(resp.value.body, nullptr, false);
    std::string().swap(resp.value.body);
    if (!doc.is_discarded() && doc.value("code", -1) == 0 && doc.contains("data") && doc["data"].is_object()) {
        const auto& d = doc["data"];
        __atomic_store_n(&videoLiked_, d.value("like", false) ? 1 : 0, __ATOMIC_RELEASE);
        __atomic_store_n(&videoCoins_, d.value("coin", 0), __ATOMIC_RELEASE);
        __atomic_store_n(&videoFav_, d.value("favorite", false) ? 1 : 0, __ATOMIC_RELEASE);
    }
}
void PlaybackOsd::executeMiniLikeAction(int cmd, HttpClient& http) {
    if (aid_ == 0 || miniInfo_.csrf.empty() || overlayStop_) return;
    std::string url;
    std::string form = "aid=" + std::to_string(aid_) + "&csrf=" + miniInfo_.csrf;
    if (cmd == 3) {
        url = "https://api.bilibili.com/x/web-interface/archive/like/triple";
    } else {
        url = "https://api.bilibili.com/x/web-interface/archive/like";
        form += (cmd == 2) ? "&like=2" : "&like=1";
    }
    BiliHttpResponse resp{};
    bili_http_post_response(url.c_str(), form.c_str(), &resp, 64 * 1024);
    bool ok = false;
    if (!resp.failure && resp.text) {
        const auto doc = nlohmann::json::parse(resp.text, nullptr, false);
        if (!doc.is_discarded() && doc.value("code", -1) == 0) {
            ok = true;
            if (cmd == 3 && doc.contains("data") && doc["data"].is_object()) {
                const auto& d = doc["data"];
                if (d.contains("like")) __atomic_store_n(&videoLiked_, d.value("like", true) ? 1 : 0, __ATOMIC_RELEASE);
                if (d.contains("multiply")) {
                    const int mul = d.value("multiply", 0);
                    if (mul > 0) __atomic_store_n(&videoCoins_, std::min(2, std::max(mul, __atomic_load_n(&videoCoins_, __ATOMIC_ACQUIRE))), __ATOMIC_RELEASE);
                }
                if (d.contains("fav")) __atomic_store_n(&videoFav_, d.value("fav", true) ? 1 : 0, __ATOMIC_RELEASE);
            }
        }
    }
    if (resp.text) bili_http_free(resp.text);
    if (!ok && !overlayStop_) {
        __atomic_store_n(&miniToastCode_, 5, __ATOMIC_RELEASE);
        fetchVideoRelation(http);
    }
}
void PlaybackOsd::fetchMiniComments(HttpClient& http, int nextCursor, bool append) {
    std::vector<MiniCommentEntry> entries;
    int finalState = append ? 1 : 2;
    if (aid_ != 0 && !overlayStop_) {
        auto resp = http.get("https://api.bilibili.com/x/v2/reply/main?mode=3&next=" + std::to_string(nextCursor) +
                             "&oid=" + std::to_string(aid_) + "&plat=1&type=1", ErrorOperation::Request, false);
        if (resp && !overlayStop_) {
            const auto doc = nlohmann::json::parse(resp.value.body, nullptr, false);
            std::string().swap(resp.value.body);
            if (!doc.is_discarded() && doc.value("code", -1) == 0 && doc.contains("data") && doc["data"].is_object()) {
                const auto& data = doc["data"];
                if (data.contains("cursor") && data["cursor"].is_object()) {
                    commentNextCursor_ = data["cursor"].value("next", 0);
                    commentEnd_ = data["cursor"].value("is_end", false);
                } else commentEnd_ = true;
                std::set<int64_t> seen;
                auto fmtShort = [](int64_t v) -> std::string {
                    char buf[24]{};
                    if (v >= 10000) std::snprintf(buf, sizeof(buf), "%.1f万", static_cast<double>(v) / 1e4);
                    else std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
                    return buf;
                };
                auto cleanText = [](const std::string& src, size_t maxBytes) -> std::string {
                    std::string out;
                    out.reserve(std::min(src.size(), maxBytes + 8));
                    for (char c : src) {
                        if (c == '\r' || c == '\n' || c == '\t') {
                            if (!out.empty() && out.back() != ' ') out.push_back(' ');
                        } else out.push_back(c);
                        if (out.size() >= maxBytes && (static_cast<unsigned char>(c) & 0xc0u) != 0x80u) break;
                    }
                    return out;
                };
                auto addReply = [&](const nlohmann::json& item, bool pinned) {
                    if (!item.is_object() || entries.size() >= 16) return;
                    const int64_t rpid = item.value("rpid", int64_t{0});
                    if (rpid != 0 && !seen.insert(rpid).second) return;
                    std::string author = (item.contains("member") && item["member"].is_object())
                        ? item["member"].value("uname", std::string{}) : std::string{};
                    std::string msg = (item.contains("content") && item["content"].is_object())
                        ? item["content"].value("message", std::string{}) : std::string{};
                    if (msg.empty()) return;
                    const int64_t like = item.value("like", int64_t{0});
                    const int64_t rcount = item.value("rcount", int64_t{0});
                    std::string meta;
                    if (like > 0) meta += std::string(ICON_LIKE) + " " + fmtShort(like);
                    if (rcount > 0) { if (!meta.empty()) meta += "  "; meta += fmtShort(rcount) + "回复"; }
                    MiniCommentEntry entry;
                    entry.pinned = pinned;
                    entry.replyCount = static_cast<int>(rcount);
                    entry.author = pinned ? ("[置顶] " + author) : author;
                    entry.meta = std::move(meta);
                    entry.message = cleanText(msg, 420);
                    if (item.contains("replies") && item["replies"].is_array()) {
                        for (const auto& sub : item["replies"]) {
                            if (!sub.is_object() || entry.subReplies.size() >= 3) break;
                            std::string sa = (sub.contains("member") && sub["member"].is_object())
                                ? sub["member"].value("uname", std::string{}) : std::string{};
                            std::string sm = (sub.contains("content") && sub["content"].is_object())
                                ? sub["content"].value("message", std::string{}) : std::string{};
                            if (!sm.empty()) entry.subReplies.push_back((sa.empty() ? "" : (sa + ": ")) + cleanText(sm, 160));
                        }
                    }
                    entries.push_back(std::move(entry));
                };
                if (!append) {
                    if (data.contains("top") && data["top"].is_object() && data["top"].contains("upper"))
                        addReply(data["top"]["upper"], true);
                    if (data.contains("top_replies") && data["top_replies"].is_array())
                        for (const auto& r : data["top_replies"]) addReply(r, true);
                }
                if (data.contains("replies") && data["replies"].is_array())
                    for (const auto& r : data["replies"]) addReply(r, false);
                finalState = 1;
            }
        }
    }
    if (overlayStop_) return;
    std::set<uint32_t> uniqueCps;
    auto collect = [&](const std::string& s) {
        for (size_t pos = 0; pos < s.size();) {
            const uint32_t cp = bitmapNext(s, pos);
            if (!pspapp::isButtonIcon(cp) && cp < 0xE100u) uniqueCps.insert(cp);
        }
    };
    for (const auto& e : entries) {
        collect(e.author); collect(e.meta); collect(e.message);
        for (const auto& sr : e.subReplies) collect(sr);
    }
    std::vector<StagedGlyph12> stagedGlyphs;
    stagedGlyphs.reserve(std::min<size_t>(uniqueCps.size(), 512));
    for (uint32_t cp : uniqueCps) {
        if (overlayStop_) return;
        const auto* g = bitmapGlyph(cp, 12);
        if (!g || g->width > 14 || g->height > 16) continue;
        StagedGlyph12 sg{};
        sg.cp = cp; sg.width = g->width; sg.height = g->height; sg.advance = g->advance;
        for (unsigned y = 0; y < g->height; ++y)
            for (unsigned x = 0; x < g->width; ++x)
                sg.pixels[y * 14 + x] = static_cast<unsigned char>(((g->alpha[(y * g->width + x) / 2] >> (((y * g->width + x) % 2) * 4)) & 15) * 17);
        stagedGlyphs.push_back(sg);
    }
    if (overlayLock_ >= 0 && !overlayStop_) {
        sceKernelWaitSema(overlayLock_, 1, nullptr);
        stagedMiniComments_.swap(entries);
        stagedMiniGlyphs_.swap(stagedGlyphs);
        stagedMiniCommentsState_ = finalState;
        stagedMiniCommentsAppend_ = append;
        miniCommentsPending_ = true;
        sceKernelSignalSema(overlayLock_, 1);
    }
}
void PlaybackOsd::drawMiniCover(int relIdx, int x, int y, int w, int h, unsigned fallbackColor) {
    for (int i = 0; i < kMiniCoverSlots; ++i) {
        if (miniCovers_[i].relatedIndex == relIdx &&
            __atomic_load_n(&miniCovers_[i].ready, __ATOMIC_ACQUIRE) && miniCovers_[i].pixels) {
            sceGuDisable(GU_BLEND);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_5650, 0, 0, 0);
            sceGuTexImage(0, 128, 64, 128, miniCovers_[i].pixels.get());
            sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
            sceGuTexFilter(GU_NEAREST, GU_NEAREST);
            sceGuTexWrap(GU_CLAMP, GU_CLAMP);
            struct V { unsigned short u, v; short x, y, z; };
            auto* v = static_cast<V*>(sceGuGetMemory(2 * sizeof(V)));
            v[0] = {0, 0, static_cast<short>(x), static_cast<short>(y), 0};
            v[1] = {static_cast<unsigned short>(w), static_cast<unsigned short>(h),
                    static_cast<short>(x + w), static_cast<short>(y + h), 0};
            sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, v);
            bindAtlas();
            return;
        }
    }
    rectangle(x, y, w, h, fallbackColor);
}
void PlaybackOsd::drawMiniPlayer(const PspVideoYuvFrame* yuvFrame, PspVideoPixelFormat format, const PspVideoStatus& status) {
    namespace dl = pspapp::detail_layout;
    const auto p = dl::paletteFor(preferences_);
    const bool collapsed = status.mini_focus != 0;
    const int minTab = miniInfo_.hasCollection ? -1 : 0;
    const int activeTab = std::clamp(status.mini_tab, minTab, 2);
    const int activeAction = std::clamp(status.mini_action, 0, 4);
    const char* confirmBtn = preferences_.confirmWithCircle ? BTN_CIRCLE : BTN_CROSS;
    const char* backBtn = preferences_.confirmWithCircle ? BTN_CROSS : BTN_CIRCLE;
    const bool liked0 = __atomic_load_n(&videoLiked_, __ATOMIC_ACQUIRE) != 0;
    const int coins0 = __atomic_load_n(&videoCoins_, __ATOMIC_ACQUIRE);
    const bool faved0 = __atomic_load_n(&videoFav_, __ATOMIC_ACQUIRE) != 0;
    const uint64_t nowUs = sceKernelGetSystemTimeWide();
    auto fmtShortCnt = [](uint64_t v) -> std::string {
        char buf[32]{};
        if (v >= 100000000ULL) std::snprintf(buf, sizeof(buf), "%.1f亿", static_cast<double>(v) / 1e8);
        else if (v >= 10000ULL) std::snprintf(buf, sizeof(buf), "%.1f万", static_cast<double>(v) / 1e4);
        else std::snprintf(buf, sizeof(buf), "%llu", static_cast<unsigned long long>(v));
        return buf;
    };
    if (status.mini_like_seq != lastLikeSeq_) {
        lastLikeSeq_ = status.mini_like_seq;
        if (miniInfo_.csrf.empty()) {
            __atomic_store_n(&miniToastCode_, 4, __ATOMIC_RELEASE);
            miniToastUntil_ = nowUs + 2200000ULL;
        } else if (status.mini_like_cmd == 1) {
            const bool nextLiked = !liked0;
            __atomic_store_n(&videoLiked_, nextLiked ? 1 : 0, __ATOMIC_RELEASE);
            if (nextLiked) ++miniInfo_.likeCount;
            else if (miniInfo_.likeCount > 0) --miniInfo_.likeCount;
            miniInfo_.likeText = fmtShortCnt(miniInfo_.likeCount);
            __atomic_store_n(&pendingLikeCmd_, nextLiked ? 1 : 2, __ATOMIC_RELEASE);
            __atomic_store_n(&miniToastCode_, nextLiked ? 1 : 2, __ATOMIC_RELEASE);
            miniToastUntil_ = nowUs + 2000000ULL;
        } else if (status.mini_like_cmd == 2) {
            if (!liked0) { __atomic_store_n(&videoLiked_, 1, __ATOMIC_RELEASE); ++miniInfo_.likeCount; }
            if (coins0 < 2) {
                const int add = 2 - coins0;
                __atomic_store_n(&videoCoins_, 2, __ATOMIC_RELEASE);
                miniInfo_.coinCount += static_cast<uint64_t>(add);
            }
            if (!faved0) { __atomic_store_n(&videoFav_, 1, __ATOMIC_RELEASE); ++miniInfo_.favCount; }
            miniInfo_.likeText = fmtShortCnt(miniInfo_.likeCount);
            miniInfo_.coinText = fmtShortCnt(miniInfo_.coinCount);
            miniInfo_.favText = fmtShortCnt(miniInfo_.favCount);
            __atomic_store_n(&pendingLikeCmd_, 3, __ATOMIC_RELEASE);
            __atomic_store_n(&miniToastCode_, 3, __ATOMIC_RELEASE);
            miniToastUntil_ = nowUs + 2500000ULL;
        }
    }
    const bool liked = __atomic_load_n(&videoLiked_, __ATOMIC_ACQUIRE) != 0;
    const bool coined = __atomic_load_n(&videoCoins_, __ATOMIC_ACQUIRE) > 0;
    const bool faved = __atomic_load_n(&videoFav_, __ATOMIC_ACQUIRE) != 0;
    const int holdPct = std::clamp(status.mini_like_hold_pct, 0, 100);
    const int pulsePct = std::clamp(status.mini_like_pulse_pct, 0, 100);
    const int pulseKind = status.mini_like_pulse_kind;

    const int vx = collapsed ? dl::kColVideoX : dl::kExpVideoX;
    const int vy = collapsed ? dl::kColVideoY : dl::kExpVideoY;
    const int vw = collapsed ? dl::kColVideoW : dl::kExpVideoW;
    const int vh = collapsed ? dl::kColVideoH : dl::kExpVideoH;
    const int tabY = collapsed ? dl::kColTabY : dl::kExpTabY;
    const int contentY = collapsed ? dl::kColContentY : dl::kExpContentY;

    sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(page_ * frameBytes), 512);
    sceGuDisable(GU_BLEND);
    rectangle(0, 0, dl::kScreenW, dl::kScreenH, p.bg);
    if (collapsed) rectangle(0, 0, dl::kScreenW, dl::kColStageH, p.appBar);

    if (yuvFrame) {
        yuv_.drawInBox(*yuvFrame, vx, vy, vw, vh);
        sceGuTexSync();
        sceGuCopyImage(GU_PSM_8888, vx, vy, vw, vh, 512, vram(page_ * frameBytes),
                       0, 0, 512, vram(2 * frameBytes));
        sceGuTexSync();
        miniCleanValid_ = true; miniCleanW_ = vw; miniCleanH_ = vh;
    } else if (format == PSP_VIDEO_PIXEL_FORMAT_RGBA8888 && haveFrame_) {
        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexMode(GU_PSM_8888, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, vram(2 * frameBytes));
        sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        struct V { unsigned short u, v; short x, y, z; };
        auto* v = static_cast<V*>(sceGuGetMemory(2 * sizeof(V)));
        v[0] = {0, 0, static_cast<short>(vx), static_cast<short>(vy), 0};
        v[1] = {480, 272, static_cast<short>(vx + vw), static_cast<short>(vy + vh), 0};
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, v);
        sceGuDisable(GU_TEXTURE_2D);
        miniCleanValid_ = true; miniCleanW_ = 480; miniCleanH_ = 272;
    } else if (miniCleanValid_ && miniCleanW_ > 0 && miniCleanH_ > 0) {
        if (miniCleanW_ == vw && miniCleanH_ == vh) {
            sceGuCopyImage(GU_PSM_8888, 0, 0, vw, vh, 512, vram(2 * frameBytes),
                           vx, vy, 512, vram(page_ * frameBytes));
            sceGuTexSync();
        } else {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_8888, 0, 0, 0);
            sceGuTexImage(0, 512, 512, 512, vram(2 * frameBytes));
            sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            struct V { unsigned short u, v; short x, y, z; };
            auto* v = static_cast<V*>(sceGuGetMemory(2 * sizeof(V)));
            v[0] = {0, 0, static_cast<short>(vx), static_cast<short>(vy), 0};
            v[1] = {static_cast<unsigned short>(miniCleanW_), static_cast<unsigned short>(miniCleanH_),
                    static_cast<short>(vx + vw), static_cast<short>(vy + vh), 0};
            sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, v);
            sceGuDisable(GU_TEXTURE_2D);
        }
    } else {
        rectangle(vx, vy, vw, vh, 0xff141418u);
    }

    bindAtlas();

    char elapsed[24], dur[24], times[56];
    timestamp(elapsed, sizeof(elapsed), status.position_ms);
    if (status.duration_ms > 0) timestamp(dur, sizeof(dur), status.duration_ms);
    else std::snprintf(dur, sizeof(dur), "--:--");
    std::snprintf(times, sizeof(times), "%s / %s", elapsed, dur);

    auto drawMatButton = [&](int x, int y, int w, int h, const std::string& label, bool primary, bool focused = false) {
        const unsigned bg = primary ? p.pink : (focused ? p.selectFill : p.panelRaised);
        const unsigned fg = primary ? p.onPrimary : (focused ? p.onSelect : p.text);
        if (!p.hig && (primary || focused)) fillRounded(x, y + 1, w, h, p.cornerRadius, p.shadow);
        fillRounded(x, y, w, h, p.cornerRadius, bg);
        const int tw = measureNative(label, 12);
        textNative(x + std::max(2, (w - tw) / 2), y + (h - 14) / 2, label, fg, x + w - 2, 12);
    };

    auto drawShockwave = [&](float cx, float cy, float radius, float thickness, unsigned col,
                             int clipX, int clipY, int clipW, int clipH) {
        if (radius <= 0.5f || thickness <= 0.1f || (col >> 24) == 0) return;
        sceGuScissor(std::max(0, clipX), std::max(0, clipY),
                     std::min(screenW_, clipX + clipW), std::min(screenH_, clipY + clipH));
        sceGuDisable(GU_TEXTURE_2D);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
        constexpr int kSegs = 28;
        struct RingV { unsigned color; float x, y, z; };
        auto* v = static_cast<RingV*>(sceGuGetMemory((kSegs + 1) * 2 * sizeof(RingV)));
        const float rIn = std::max(0.0f, radius - thickness * 0.5f);
        const float rOut = radius + thickness * 0.5f;
        for (int i = 0; i <= kSegs; ++i) {
            const float a = static_cast<float>(i) * (6.2831853f / static_cast<float>(kSegs));
            const float ca = std::cos(a), sa = std::sin(a);
            v[i * 2]     = {col, cx + ca * rOut, cy + sa * rOut, 0.0f};
            v[i * 2 + 1] = {col, cx + ca * rIn,  cy + sa * rIn,  0.0f};
        }
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       (kSegs + 1) * 2, nullptr, v);
        sceGuScissor(0, 0, screenW_, screenH_);
        bindAtlas();
    };

    auto springScaleFor = [](int hPct, int pPct) -> float {
        if (hPct > 55) return 1.0f - 0.14f * (static_cast<float>(hPct - 55) / 45.0f);
        if (pPct > 0) {
            const float t = static_cast<float>(100 - pPct) / 100.0f;
            if (t < 0.22f) {
                const float u = t / 0.22f;
                return 0.86f + 0.48f * (1.0f - (1.0f - u) * (1.0f - u));
            }
            if (t < 0.46f) return 1.34f - 0.42f * ((t - 0.22f) / 0.24f);
            if (t < 0.72f) return 0.92f + 0.14f * ((t - 0.46f) / 0.26f);
            return 1.06f - 0.06f * ((t - 0.72f) / 0.28f);
        }
        return 1.0f;
    };

    auto drawIconScaled = [&](const char* iconUtf8, int cx, int cy, float scale, unsigned col) {
        size_t pos = 0;
        const uint32_t cp = bitmapNext(iconUtf8, pos);
        const Glyph* g = nullptr;
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 12) { g = &glyphs_[i]; break; }
        if (!g) return;
        const int dw = std::max(4, static_cast<int>(std::lround(g->width * scale)));
        const int dh = std::max(4, static_cast<int>(std::lround(g->height * scale)));
        const int dx = cx - dw / 2;
        const int dy = cy - dh / 2;
        sceGuEnable(GU_TEXTURE_2D);
        if (std::fabs(scale - 1.0f) >= 0.01f) sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuColor(col);
        struct V { unsigned short u, v; short x, y, z; };
        auto* v = static_cast<V*>(sceGuGetMemory(2 * sizeof(V)));
        v[0] = {g->u, g->v, static_cast<short>(dx), static_cast<short>(dy), 0};
        v[1] = {static_cast<unsigned short>(g->u + g->width),
                static_cast<unsigned short>(g->v + g->height),
                static_cast<short>(dx + dw), static_cast<short>(dy + dh), 0};
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, nullptr, v);
        if (std::fabs(scale - 1.0f) >= 0.01f) sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    };

    auto drawTripleTile = [&](int tileIdx, int x, int y, int w, int h, const char* iconUtf8, const std::string& val, bool active, bool focused) {
        const bool charging = holdPct > 0;
        const bool pulsing = pulsePct > 0 && (pulseKind == 2 || (pulseKind == 1 && tileIdx == 0));
        drawMaterialCard(x, y, w, h, focused || active || charging || pulsing, p.panel,
                         (focused || charging || pulsing) ? p.selectFill : p.panelRaised,
                         p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
        if (charging) {
            const unsigned glowA = static_cast<unsigned>(16 + (holdPct * 34) / 100);
            rectangle(x + 1, y + 1, w - 2, h - 2, (glowA << 24) | (p.pink & 0x00ffffffu));
        } else if (pulsing) {
            const float t = static_cast<float>(100 - pulsePct) / 100.0f;
            if (t < 0.65f) {
                const float fade = 1.0f - (t / 0.65f);
                const unsigned bgA = static_cast<unsigned>(fade * 58.0f);
                rectangle(x + 1, y + 1, w - 2, h - 2, (bgA << 24) | (p.pink & 0x00ffffffu));
            }
            if (t < 0.78f) {
                const float u = t / 0.78f;
                const float ease = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
                const unsigned ringA = static_cast<unsigned>((1.0f - u) * 225.0f);
                drawShockwave(static_cast<float>(x + w / 2), static_cast<float>(y + 10),
                              5.0f + ease * 27.0f, 2.8f - u * 2.3f,
                              (ringA << 24) | (p.pink & 0x00ffffffu),
                              x + 1, y + 1, w - 2, h - 2);
            }
            if (pulseKind == 2 && t > 0.08f && t < 0.82f) {
                const float u = (t - 0.08f) / 0.74f;
                const float ease = 1.0f - (1.0f - u) * (1.0f - u);
                const unsigned ringA = static_cast<unsigned>((1.0f - u) * 175.0f);
                drawShockwave(static_cast<float>(x + w / 2), static_cast<float>(y + 10),
                              4.0f + ease * 21.0f, 1.8f - u * 1.4f,
                              (ringA << 24) | 0x0052c4ffu,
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
        const float scale = (charging || pulsing) ? springScaleFor(charging ? holdPct : 0, pulsing ? pulsePct : 0) : 1.0f;
        const unsigned iconCol = (active || focused || charging || pulsing) ? p.pink : p.text;
        const unsigned valCol = (active || focused || charging || pulsing) ? p.onSelect : p.textDim;
        drawIconScaled(iconUtf8, x + w / 2 + jx, y + 10 + jy, scale, iconCol);
        const std::string textVal = val.empty() ? "0" : val;
        const int vwText = measureNative(textVal, 12);
        textNative(x + std::max(2, (w - vwText) / 2), y + 18, textVal, valCol, x + w - 2, 12);
    };

    if (!collapsed) {
        if (!p.hig) rectangle(vx, vy + vh, vw, 1, p.shadow);
        rectangle(vx, vy + vh - 18, vw, 18, 0x8c000000u);
        rectangle(vx, vy + vh - 2, vw, 2, 0x44ffffffu);
        if (status.duration_ms > 0) {
            const int prog = static_cast<int>(std::clamp<int64_t>(status.position_ms, 0, status.duration_ms) * vw / status.duration_ms);
            rectangle(vx, vy + vh - 2, prog, 2, p.pink);
        }
        textNative(vx + 6, vy + vh - 17, times, 0xffffffffu, vx + 146, 12);
        if (status.paused) {
            const int pw = measureNative("已暂停", 12);
            textNative(vx + vw - pw - 6, vy + vh - 17, "已暂停", 0xffffffffu, vx + vw - 2, 12);
        } else if (!haveFrame_) {
            const int stageIdx = status.startup_stage == PSP_VIDEO_STAGE_AUDIO_INIT ? 1
                               : status.startup_stage == PSP_VIDEO_STAGE_PLAY ? 2 : 0;
            const int sw = measureNative(startupLabels_[stageIdx], 12);
            const int sx = vx + (vw - sw) / 2;
            fillRounded(sx - 10, vy + 66, sw + 20, 22, p.cornerRadius, 0xc0000000u);
            textNative(sx, vy + 69, startupLabels_[stageIdx], 0xffffffffu, sx + sw + 4, 12);
        } else if (activeAction == 0) {
            const std::string fullHint = std::string(confirmBtn) + " 全屏";
            const int fw = measureNative(fullHint, 12);
            textNative(vx + vw - fw - 6, vy + vh - 17, fullHint, 0xffffffffu, vx + vw - 2, 12);
        }

        // Right-side clean video header + selectable 三连 icons + Fullscreen/Music buttons (no cluttered top hints!).
        wrappedText14(dl::kExpSideX, 4, title_, p.text, dl::kExpSideW, 2, 19);
        textNative(dl::kExpSideX, 46, std::string(BTN_TRIANGLE) + " " + miniInfo_.author, p.text, dl::kExpSideX + dl::kExpSideW, 12);
        if (!miniInfo_.stats.empty()) {
            textNative(dl::kExpSideX, 64, miniInfo_.stats, p.textDim, dl::kExpSideX + dl::kExpSideW, 12);
        }
        drawTripleTile(0, dl::kExpSideX, 86, 56, 36, ICON_LIKE, miniInfo_.likeText, liked, activeAction == 1);
        drawTripleTile(1, dl::kExpSideX + 60, 86, 56, 36, ICON_COIN, miniInfo_.coinText, coined, activeAction == 2);
        drawTripleTile(2, dl::kExpSideX + 120, 86, 56, 36, ICON_FAV, miniInfo_.favText, faved, activeAction == 3);

        if (holdPct > 0) {
            fillRounded(dl::kExpSideX, 130, dl::kExpSideW, 24, p.cornerRadius, p.selectFill);
            const int barW = std::max(4, (dl::kExpSideW * holdPct) / 100);
            fillRounded(dl::kExpSideX, 130, barW, 24, p.cornerRadius, 0x55000000u | (p.pink & 0x00ffffffu));
            const std::string tip = "长按一键三连…";
            const int tw = measureNative(tip, 12);
            textNative(dl::kExpSideX + (dl::kExpSideW - tw) / 2, 135, tip, p.pink, dl::kExpSideX + dl::kExpSideW - 2, 12);
        } else {
            drawMatButton(dl::kExpSideX, 130, 85, 24, activeAction == 0 ? (std::string(confirmBtn) + " 全屏") : "全屏", activeAction == 0);
            drawMatButton(dl::kExpSideX + 91, 130, 85, 24, std::string(ICON_MUSIC) + " 音乐", activeAction == 4, activeAction == 4);
        }
        const int toastCode = __atomic_load_n(&miniToastCode_, __ATOMIC_ACQUIRE);
        if (toastCode != 0 && nowUs < miniToastUntil_) {
            const char* msg = toastCode == 1 ? "已点赞"
                            : toastCode == 2 ? "已取消点赞"
                            : toastCode == 3 ? "一键三连成功"
                            : toastCode == 4 ? "请先登录"
                            : "操作失败";
            const int mw = measureNative(msg, 12);
            const int pw = mw + 18;
            const int px = dl::kExpSideX + (dl::kExpSideW - pw) / 2;
            fillRounded(px, 64, pw, 18, p.cornerRadius, 0xd8181820u);
            textNative(px + 9, 66, msg, toastCode == 3 ? p.pink : 0xffffffffu, px + pw - 2, 12);
        }
    } else {
        if (status.paused) {
            const int pw = measureNative("已暂停", 12);
            rectangle(vx + vw - pw - 8, vy + vh - 16, pw + 8, 16, 0xb8000000u);
            textNative(vx + vw - pw - 4, vy + vh - 16, "已暂停", 0xffffffffu, vx + vw, 12);
        }
        rectangle(0, dl::kColVideoH - 2, dl::kColVideoW, 2, 0x44ffffffu);
        if (status.duration_ms > 0) {
            const int progV = static_cast<int>(std::clamp<int64_t>(status.position_ms, 0, status.duration_ms) * dl::kColVideoW / status.duration_ms);
            rectangle(0, dl::kColVideoH - 2, progV, 2, p.pink);
        }
        textNative(dl::kColMetaX, 6, title_, p.onAppBar, dl::kColMetaX + dl::kColMetaW, 14);
        textNative(dl::kColMetaX, 27, miniInfo_.author, p.appBarDim, dl::kColMetaX + 198, 12);
        const int twTime = measureNative(times, 12);
        textNative(dl::kColMetaX + dl::kColMetaW - twTime, 27, times, p.appBarDim, dl::kColMetaX + dl::kColMetaW, 12);

        auto drawCompactChip = [&](int x, int y, int w, const char* iconUtf8, const std::string& val, bool active) {
            fillRounded(x, y, w, 22, p.cornerRadius, active ? p.selectFill : p.panelRaised);
            const std::string s = std::string(iconUtf8) + (val.empty() ? "0" : val);
            const int sw = measureNative(s, 12);
            textNative(x + std::max(2, (w - sw) / 2), y + 4, s, active ? p.pink : p.text, x + w - 2, 12);
        };
        drawCompactChip(dl::kColMetaX, 47, 58, ICON_LIKE, miniInfo_.likeText, liked);
        drawCompactChip(dl::kColMetaX + 62, 47, 54, ICON_COIN, miniInfo_.coinText, coined);
        drawCompactChip(dl::kColMetaX + 120, 47, 54, ICON_FAV, miniInfo_.favText, faved);
        drawMatButton(dl::kColMetaX + 178, 47, 62, 22, std::string(confirmBtn) + " 全屏", activeTab == 0);
        drawMatButton(dl::kColMetaX + 244, 47, 60, 22, std::string(ICON_MUSIC) + " 音乐", false);

        rectangle(dl::kColMetaX, 78, dl::kColMetaW, 2, p.line);
        if (status.duration_ms > 0) {
            const int prog = static_cast<int>(std::clamp<int64_t>(status.position_ms, 0, status.duration_ms) * dl::kColMetaW / status.duration_ms);
            rectangle(dl::kColMetaX, 78, prog, 2, p.pink);
        }
        rectangle(0, dl::kColStageH - 1, dl::kScreenW, 1, p.line);
    }

    // 3. Full-Width Material 2 Tab Bar: [ 合集 ] | 简介 | 评论 N | 推荐  (L/R purely switch tabs!)
    {
        rectangle(0, tabY, dl::kScreenW, dl::kTabH, p.appBar);
        if (!collapsed) rectangle(0, tabY, dl::kScreenW, 1, p.line);
        int tx = dl::kMarginX;
        auto drawTab = [&](const std::string& label, int tabId) {
            const bool active = (activeTab == tabId);
            const int tw = measureNative(label, 14) + 12;
            textNative(tx + 6, tabY + 3, label, active ? p.pink : p.appBarDim, tx + tw, 14);
            if (active) rectangle(tx + 4, tabY + dl::kTabH - 2, tw - 8, 2, p.pink);
            tx += tw + 12;
        };
        if (miniInfo_.hasCollection) drawTab("合集", -1);
        drawTab("简介", 0);
        std::string cmtLabel = "评论";
        if (miniCommentsState_ == 1 && !miniComments_.empty())
            cmtLabel += " " + std::to_string(miniComments_.size()) + (commentEnd_ ? "" : "+");
        drawTab(cmtLabel, 1);
        drawTab("推荐", 2);

        const std::string tabCue = collapsed
            ? (std::string(BTN_L) + std::string(BTN_R) + " 切页  " + std::string(BTN_UP) + " 放大")
            : (std::string(BTN_L) + std::string(BTN_R) + " 切页  " + std::string(BTN_DOWN) + " 下翻");
        const int cw = measureNative(tabCue, 12);
        textNative(dl::kScreenW - dl::kMarginX - cw, tabY + 4, tabCue, p.appBarDim, dl::kScreenW - 4, 12);
        if (p.hig) rectangle(0, tabY + dl::kTabH - 1, dl::kScreenW, 1, p.line);
        else drawMaterialShadowDown(0, tabY + dl::kTabH, dl::kScreenW, p.shadowStrong, p.shadow, false);
    }

    auto drawScrollbar = [&](int topY, int trackH, int pos, int visible, int total) {
        if (total <= visible || total <= 0) return;
        const int barH = std::max(18, trackH * visible / total);
        const int barY = topY + ((trackH - barH) * std::clamp(pos, 0, total - 1)) / std::max(1, total - 1);
        rectangle(dl::kScreenW - 4, topY, 2, trackH, p.line);
        rectangle(dl::kScreenW - 4, barY, 2, barH, p.pink);
    };

    // 4. Full-Width Material 2 Elevated Card Area (x = 8..472, w = 464px)
    if (activeTab == -1) {
        const int cardH = collapsed ? 96 : 58;
        drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, cardH, false,
                         p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
        textNative(dl::kMarginX + 12, contentY + 18, std::string(confirmBtn) + " 打开合集选集", p.text, dl::kMarginX + dl::kContentW - 12, 12);
    } else if (activeTab == 0) {
        const int cardH = collapsed ? 132 : 58;
        drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, cardH, false,
                         p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
        const std::string& desc = miniInfo_.description.empty() ? std::string("暂无视频简介") : miniInfo_.description;
        const int lines = collapsed ? dl::kColDescLines : dl::kExpDescLines;
        const int skip = collapsed ? status.mini_desc_scroll : 0;
        wrappedText12(dl::kMarginX + 10, contentY + 4, desc, p.text, dl::kContentW - 20, lines, dl::kDescLineH, skip);
        if (collapsed) drawScrollbar(contentY + 4, cardH - 8, skip, 8, 24);
    } else if (activeTab == 1) {
        if (miniCommentsState_ == 0) {
            drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, 44, false, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
            textNative(dl::kMarginX + 12, contentY + 14, "正在加载评论…", p.textDim, dl::kMarginX + dl::kContentW - 12, 12);
        } else if (miniComments_.empty()) {
            drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, 44, false, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
            textNative(dl::kMarginX + 12, contentY + 14, "暂无评论", p.textDim, dl::kMarginX + dl::kContentW - 12, 12);
        } else if (!collapsed) {
            drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, 59, false, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
            const int count = std::min<int>(2, static_cast<int>(miniComments_.size()));
            for (int i = 0; i < count; ++i) {
                const auto& c = miniComments_[static_cast<size_t>(i)];
                const int cy = contentY + 2 + i * 29;
                textNative(dl::kMarginX + 10, cy, c.author, c.pinned ? p.pink : p.textDim, dl::kMarginX + 300, 12);
                if (!c.meta.empty()) {
                    const int mw = measureNative(c.meta, 12);
                    textNative(dl::kMarginX + dl::kContentW - mw - 10, cy, c.meta, p.textDim, dl::kMarginX + dl::kContentW - 8, 12);
                }
                textNative(dl::kMarginX + 10, cy + 13, c.message, p.text, dl::kMarginX + dl::kContentW - 10, 12);
                if (i == 0 && count > 1) rectangle(dl::kMarginX + 10, cy + 28, dl::kContentW - 20, 1, p.line);
            }
        } else if (status.mini_comment_expanded != 0) {
            const int total = static_cast<int>(miniComments_.size());
            const int sel = std::clamp(status.mini_comment_selected, 0, total - 1);
            const auto& c = miniComments_[static_cast<size_t>(sel)];
            drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, 132, true, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
            textNative(dl::kMarginX + 10, contentY + 5, c.author, c.pinned ? p.pink : p.onSelect, dl::kMarginX + 300, 12);
            if (!c.meta.empty()) {
                const int mw = measureNative(c.meta, 12);
                textNative(dl::kMarginX + dl::kContentW - mw - 10, contentY + 5, c.meta, p.textDim, dl::kMarginX + dl::kContentW - 8, 12);
            }
            rectangle(dl::kMarginX + 10, contentY + 21, dl::kContentW - 20, 1, p.line);
            std::string fullBlock = c.message;
            if (!c.subReplies.empty()) {
                fullBlock += "\n";
                for (const auto& sr : c.subReplies) fullBlock += "\n" + sr;
            }
            wrappedText12(dl::kMarginX + 10, contentY + 25, fullBlock, p.text, dl::kContentW - 22, 7, 15, status.mini_comment_detail_scroll);
            drawScrollbar(contentY + 25, 102, status.mini_comment_detail_scroll, 7, 16);
        } else {
            const int total = static_cast<int>(miniComments_.size());
            const int sel = std::clamp(status.mini_comment_selected, 0, total - 1);
            if (!commentEnd_ && total < 48 && sel + 4 >= total) __atomic_store_n(&wantMoreComments_, 1, __ATOMIC_RELEASE);
            int first = (total > dl::kColCommentsVisible && sel > 0) ? std::min(sel, total - dl::kColCommentsVisible) : 0;
            for (int r = 0; r < dl::kColCommentsVisible && first + r < total; ++r) {
                const int idx = first + r;
                const auto& c = miniComments_[static_cast<size_t>(idx)];
                const int ry = contentY + r * dl::kColCommentStride;
                const bool isSel = (idx == sel);
                drawMaterialCard(dl::kMarginX, ry, dl::kContentW, dl::kColCommentH, isSel, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
                textNative(dl::kMarginX + 10, ry + 2, c.author, c.pinned ? p.pink : (isSel ? p.onSelect : p.textDim), dl::kMarginX + 300, 12);
                if (!c.meta.empty()) {
                    const int mw = measureNative(c.meta, 12);
                    textNative(dl::kMarginX + dl::kContentW - mw - 10, ry + 2, c.meta, p.textDim, dl::kMarginX + dl::kContentW - 8, 12);
                }
                wrappedText12(dl::kMarginX + 10, ry + 15, c.message, p.text, dl::kContentW - 20, 2, 13, 0);
            }
            drawScrollbar(contentY + 2, dl::kColCommentsVisible * dl::kColCommentStride - 5, sel, dl::kColCommentsVisible, total);
        }
    } else {
        if (miniInfo_.related.empty()) {
            drawMaterialCard(dl::kMarginX, contentY, dl::kContentW, 44, false, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
            textNative(dl::kMarginX + 12, contentY + 14, "暂无相关推荐", p.textDim, dl::kMarginX + dl::kContentW - 12, 12);
        } else {
            const int total = static_cast<int>(miniInfo_.related.size());
            const int visible = collapsed ? dl::kColRelVisible : 1;
            const int sel = std::clamp(status.mini_selected, 0, total - 1);
            int first = (collapsed && total > visible && sel > 0) ? std::min(sel, total - visible) : 0;
            for (int r = 0; r < visible && first + r < total; ++r) {
                const int idx = first + r;
                const auto& rel = miniInfo_.related[static_cast<size_t>(idx)];
                const int ry = contentY + r * dl::kRelRowStride;
                const bool isSel = collapsed && (idx == sel);
                const int rowH = collapsed ? dl::kRelRowH : 59;
                drawMaterialCard(dl::kMarginX, ry, dl::kContentW, rowH, isSel, p.panel, p.selectFill, p.outline, p.shadow, p.shadowStrong, p.cornerRadius, p.hig);
                const int cx = dl::kMarginX + 4, cy = ry + (rowH - dl::kRelCovH) / 2;
                drawMiniCover(idx, cx, cy, dl::kRelCovW, dl::kRelCovH, p.panelRaised);
                if (!rel.duration.empty()) {
                    const int dw = measureNative(rel.duration, 12);
                    rectangle(cx + dl::kRelCovW - dw - 6, cy + dl::kRelCovH - 14, dw + 6, 14, 0xb8000000u);
                    textNative(cx + dl::kRelCovW - dw - 3, cy + dl::kRelCovH - 15, rel.duration, 0xffffffffu, cx + dl::kRelCovW, 12);
                }
                const int tx = cx + dl::kRelCovW + 10, tw = dl::kMarginX + dl::kContentW - tx - 10;
                wrappedText12(tx, cy + 1, rel.title, isSel ? p.onSelect : p.text, tw, 2, 15, 0);
                std::string meta = rel.author;
                if (!rel.views.empty()) { if (!meta.empty()) meta += "   "; meta += rel.views + "播放"; }
                textNative(tx, cy + 33, meta, p.textDim, tx + tw, 12);
                if (!rel.rcmdReason.empty()) {
                    const int rw = measureNative(rel.rcmdReason, 12) + 8;
                    fillRounded(tx, cy + 45, std::min(rw, tw), 13, 3, p.selectFill);
                    textNative(tx + 4, cy + 44, rel.rcmdReason, p.onSelect, tx + tw, 12);
                } else if (!collapsed && total > 1) {
                    textNative(tx, cy + 45, std::string(BTN_DOWN) + " 下翻查看更多推荐", p.textDim, tx + tw, 12);
                }
            }
            if (collapsed) drawScrollbar(contentY + 2, dl::kColRelVisible * dl::kRelRowStride - 6, sel, dl::kColRelVisible, total);
        }
    }

    // 5. Material 2 Footer Strip — ALL secondary controls & custom BTN_* icons live cleanly here!
    rectangle(0, dl::kFooterY - 1, dl::kScreenW, 1, p.line);
    rectangle(0, dl::kFooterY, dl::kScreenW, dl::kScreenH - dl::kFooterY, p.panel);
    if (!collapsed) {
        const char* actLabel = activeAction == 1 ? " 点赞/长按三连  "
                             : activeAction == 2 ? " 投币  "
                             : activeAction == 3 ? " 收藏  "
                             : activeAction == 4 ? " 音乐  "
                             : " 全屏  ";
        textNative(dl::kMarginX, dl::kFooterY + 1,
                   std::string(BTN_LEFT_RIGHT) + " 选操作  " + std::string(confirmBtn) + actLabel +
                       std::string(BTN_L) + std::string(BTN_R) + " 切页  " +
                       std::string(BTN_SQUARE) + (miniInfo_.isLater ? " 已稍  " : " 稍后  ") +
                       std::string(BTN_START) + (status.paused ? " 继续  " : " 暂停  ") +
                       std::string(backBtn) + " 返回",
                   p.textDim, 398, 12);
    } else if (activeTab == 1 && status.mini_comment_expanded) {
        textNative(dl::kMarginX, dl::kFooterY + 1,
                   std::string(BTN_UP_DOWN) + " 滚动全文/回复  " + std::string(backBtn) + " 收起评论",
                   p.textDim, 398, 12);
    } else if (activeTab == 1) {
        textNative(dl::kMarginX, dl::kFooterY + 1,
                   std::string(BTN_UP_DOWN) + " 翻评论  " + std::string(confirmBtn) + " 展开回复  " +
                       std::string(BTN_L) + std::string(BTN_R) + " 切页  " + std::string(backBtn) + " 返回",
                   p.textDim, 398, 12);
    } else if (activeTab == 2) {
        textNative(dl::kMarginX, dl::kFooterY + 1,
                   std::string(BTN_UP_DOWN) + " 选推荐  " + std::string(confirmBtn) + " 播放  " +
                       std::string(BTN_L) + std::string(BTN_R) + " 切页  " + std::string(backBtn) + " 返回",
                   p.textDim, 398, 12);
    } else {
        textNative(dl::kMarginX, dl::kFooterY + 1,
                   std::string(BTN_UP_DOWN) + " 滚动  " + std::string(BTN_L) + std::string(BTN_R) + " 切页  " +
                       std::string(confirmBtn) + " 全屏  " + std::string(backBtn) + " 返回",
                   p.textDim, 398, 12);
    }
    {
        const int batX = 452, batY = dl::kFooterY + 4;
        ScePspDateTime localTime{};
        if (sceRtcGetCurrentClockLocalTime(&localTime) >= 0) {
            char clockText[16];
            std::snprintf(clockText, sizeof(clockText), "%02d:%02d", localTime.hour, localTime.minute);
            const int cw = measureNative(clockText, 12);
            textNative(batX - cw - 8, dl::kFooterY + 1, clockText, p.textDim, batX - 4, 12);
        }
        int percent = scePowerGetBatteryLifePercent();
        if (percent < 0 || percent > 100) percent = 100;
        const bool charging = scePowerIsBatteryCharging() > 0;
        const unsigned fillCol = charging ? 0xff7be888u : (percent <= 20 ? 0xff5252ffu : p.textDim);
        rectangle(batX, batY, 18, 1, p.textDim);
        rectangle(batX, batY + 8, 18, 1, p.textDim);
        rectangle(batX, batY + 1, 1, 7, p.textDim);
        rectangle(batX + 17, batY + 1, 1, 7, p.textDim);
        rectangle(batX + 18, batY + 2, 2, 5, p.textDim);
        const int fillW = std::clamp((percent * 14 + 50) / 100, 1, 14);
        rectangle(batX + 2, batY + 2, fillW, 5, fillCol);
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
        for (unsigned i = 0; i < count_; ++i)
            if (glyphs_[i].cp == cp && glyphs_[i].fontSize == 16) { glyph = &glyphs_[i]; break; }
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
int PlaybackOsd::draw(const void* pixels, PspVideoPixelFormat format, const PspVideoStatus& status) {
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
    const bool tv = tvOutMode_ > 0;
    const bool miniMode = !tv && status.mini_mode != 0 && miniInfo_.enabled;
    if (!miniMode && !fullscreenEntered_) __atomic_store_n(&fullscreenEntered_, 1, __ATOMIC_RELEASE);
    const bool volumeVisible = lastVolume_ >= 0 && volumeUntil_ && now < volumeUntil_;
    const bool visible = status.controls_visible || status.seeking || status.buffering || !haveFrame_;
    const bool hasOverlay = visible || volumeVisible || status.menu_open || status.paused ||
                            (shownMessage_ && now < messageUntil_) ||
                            (status.settings.danmaku_enabled && !comments_.empty()) ||
                            (status.settings.subtitle_track > 0 && !subtitles_.empty());
    if (!pixels && !miniMode && !hasOverlay && !lastHasOverlay_ && !lastMiniMode_) return 0;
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
    lastMiniMode_ = miniMode;
    const bool interlaced = isInterlacedTvMode(tvOutMode_);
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

    if (miniMode) {
        drawMiniPlayer(yuvFrame, format, status);
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplaySetFrameBuf(vram(page_ * frameBytes), 512,
                              PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        page_ ^= 1;
        lastFlipVcount_ = sceDisplayGetVcount();
        hasFlipped_ = true;
        lastDraw_ = sceKernelGetSystemTimeWide();
        return 0;
    }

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
    sceGuTexImage(0, 512, kAtlasH, 512, atlas_);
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
                const char* quality = status.settings.quality == 32 ? "480P" : "360P";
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
                const char* quality = status.settings.quality == 32 ? "480P" : "360P";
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
                label = qualityNames_[quality == 32 ? 1 : 0];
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
