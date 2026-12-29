#pragma once
#include "psp_video.h"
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

struct MiniRelatedEntry {
    std::string bvid;
    std::string picture;
    std::string title;
    std::string author;
    std::string duration;
    std::string views;
    std::string rcmdReason;
};

struct MiniCommentEntry {
    std::string author;
    std::string meta;
    std::string message;
    std::vector<std::string> subReplies;
    int replyCount = 0;
    bool pinned = false;
};

struct StagedGlyph12 {
    uint32_t cp = 0;
    unsigned char width = 0, height = 0, advance = 0;
    unsigned char pixels[14 * 16]{};
};

struct DetailMiniInfo {
    bool enabled = false;
    bool hasCollection = false;
    bool isLater = false;
    std::string author;
    std::string stats;
    uint64_t likeCount = 0;
    uint64_t coinCount = 0;
    uint64_t favCount = 0;
    std::string csrf;
    std::string likeText;
    std::string coinText;
    std::string favText;
    std::string detailStats;
    std::string description;
    std::string rcmdReason;
    std::vector<MiniRelatedEntry> related;
};

class PlaybackOsd {
public:
    PlaybackOsd(const std::string& title, const Preferences& preferences, const std::vector<DanmakuComment>& comments = {}, const std::vector<SubtitleTrack>& subtitles = {}, bool initializeDisplay = true, int tvOutMode = 0, bool tvAspect43 = false, const DetailMiniInfo& miniInfo = {});
    ~PlaybackOsd();
    void enableNetwork(const std::string& bvid, uint64_t cid, uint64_t aid, HttpClient::Transport transport = {});
    int subtitleCount() const { return static_cast<int>(subtitles_.size()); }
    const PspVideoPresenter* presenter() const { return &presenter_; }
private:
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
    struct Glyph { uint32_t cp; unsigned short u, v; unsigned char width, height, advance, fontSize; };
    static constexpr unsigned kAtlasH = 512u;
    // Four bands inside the 512x512 atlas (256 KiB total, zero extra RAM):
    // - y =   0..100 : Size 16 (18x20, 5 rows x 28 = 140) Fullscreen OSD & headline
    // - y = 100..154 : Size 14 (16x18, 3 rows x 32 =  96) Tabs & video title
    // - y = 154..190 : Custom PSP BTN_* icons, 14x14 Material action icons, & r=4 corner masks
    // - y = 192..512 : Size 12 (14x16, 20 rows x 36 = 720) Meta, cards, description & live comments
    static constexpr unsigned kGlyph14BaseY = 100u;
    static constexpr unsigned kIconBandY = 154u;
    static constexpr unsigned kCornerMaskU = 220u;
    static constexpr unsigned kCornerMaskV = 174u;
    static constexpr unsigned kGlyph12BaseY = 192u;
    static constexpr unsigned kMaxGlyphs16 = 140u;
    static constexpr unsigned kMaxGlyphs14 = 96u;
    static constexpr unsigned kMaxGlyphsIcons = 24u;
    static constexpr unsigned kMaxGlyphs12 = 720u;
    static constexpr unsigned kMaxGlyphs = kMaxGlyphs16 + kMaxGlyphs14 + kMaxGlyphsIcons + kMaxGlyphs12;
    alignas(16) unsigned char atlas_[512 * kAtlasH]{};
    alignas(16) unsigned int palette_[256]{};
    alignas(16) unsigned int commands_[16384]{};
    Glyph glyphs_[kMaxGlyphs]{};
    unsigned count16_ = 0, count14_ = 0, count12_ = 0;

    // Lightweight 100x56 RGB565 cover thumbnails (128x64 = 16 KiB each, 6 slots = 96 KiB).
    static constexpr int kMiniCoverSlots = 6;
    struct MiniCoverSlot {
        int relatedIndex = -1;
        volatile int ready = 0;
        std::unique_ptr<uint16_t, void(*)(void*)> pixels{nullptr, std::free};
    };
    MiniCoverSlot miniCovers_[kMiniCoverSlots];
    std::vector<MiniCommentEntry> miniComments_;
    std::vector<MiniCommentEntry> stagedMiniComments_;
    std::vector<StagedGlyph12> stagedMiniGlyphs_;
    int miniCommentsState_ = 0;  // 0 = loading, 1 = loaded, 2 = failed/empty
    int stagedMiniCommentsState_ = 0;
    bool miniCommentsPending_ = false;
    bool miniCommentsAppend_ = false;
    bool stagedMiniCommentsAppend_ = false;
    int commentNextCursor_ = 0;
    bool commentEnd_ = false;
    volatile int wantMoreComments_ = 0;
    volatile int videoLiked_ = 0;
    volatile int videoCoins_ = 0;
    volatile int videoFav_ = 0;
    volatile int pendingLikeCmd_ = 0;
    volatile int miniToastCode_ = 0;
    int lastLikeSeq_ = 0;
    uint64_t miniToastUntil_ = 0;
    volatile int miniCommentCountAtomic_ = 0;
    volatile int fullscreenEntered_ = 0;
    int miniCleanW_ = 0, miniCleanH_ = 0;
    void cacheButtonAndActionIcons();
    void loadCachedMiniCovers();
    void fetchMissingMiniCovers();
    void fetchVideoRelation(HttpClient& http);
    void executeMiniLikeAction(int cmd, HttpClient& http);
    void fetchMiniComments(HttpClient& http, int nextCursor, bool append);
    void applyStagedGlyphs12(const std::vector<StagedGlyph12>& staged);
    bool decodeMiniCover(int slotIdx, int relIdx, const uint8_t* data, size_t size);
    void drawMiniCover(int relIdx, int x, int y, int w, int h, unsigned fallbackColor);
    void bindAtlas();
    void fillRounded(int x, int y, int w, int h, int r, unsigned color);
    void drawMaterialShadowDown(int x, int y, int w, unsigned shadowStrong, unsigned shadow, bool suppress);
    void drawMaterialCard(int x, int y, int w, int h, bool selected, unsigned panel, unsigned selectFill,
                          unsigned outline, unsigned shadow, unsigned shadowStrong, int r, bool hig);
    struct Comment {
        int64_t timeMs = 0;
        unsigned color = 0xffffff;
        int mode = 1, width = 0, textureWidth = 0, lanes[3]{-1, -1, -1};
        std::unique_ptr<unsigned char, void(*)(void*)> pixels{nullptr, std::free};
    };
    std::vector<Comment> comments_;
    alignas(16) unsigned int commentPalette_[16]{};
    void cacheComments(const std::vector<DanmakuComment>& comments);
    void drawComments(const PspVideoStatus& status);
    void commentSprite(int x, int y, int width, unsigned color);
    std::vector<SubtitleTrack> subtitles_;
    std::vector<BitmapGlyph> subtitleGlyphs_;
    alignas(16) unsigned char subtitlePixels_[512 * 64 / 2]{};
    bool subtitleNarrow_ = false;
    int subtitleTrack_ = -1, subtitleCue_ = -1;
    void cacheSubtitles(const std::vector<SubtitleTrack>& tracks);
    void drawSubtitles(const PspVideoStatus& status);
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
    bool lastMiniMode_ = false;
    bool miniCleanValid_ = false;
    DetailMiniInfo miniInfo_;
    std::unique_ptr<uint8_t, void(*)(void*)> savedYuvBuf_{nullptr, std::free};
    size_t savedYuvCap_ = 0;
    PspVideoYuvFrame savedYuvDesc_{};
    bool haveSavedYuv_ = false;
    void saveYuvFrame(const PspVideoYuvFrame& src);
    GeYuvRenderer yuv_;
    std::string title_, seeking_, buffering_, qualityNames_[2];
    std::string menuLabels_[6], density_[3], on_, off_, noSubtitles_, display_;
    void icon(int x, int y, unsigned id);
    PspVideoPresenter presenter_{};
    void cache(const std::string& text);
    void cache14(const std::string& text);
    void cache12(const std::string& text);
    void text(int x, int y, std::string_view text, unsigned color, int right = 464, int size = 16);
    void textNative(int x, int y, std::string_view text, unsigned color, int right, int fontSize);
    int measureNative(std::string_view text, int fontSize) const;
    void wrappedText14(int x, int y, std::string_view text, unsigned color, int maxWidth, int maxLines, int lineHeight);
    void wrappedText12(int x, int y, std::string_view text, unsigned color, int maxWidth, int maxLines, int lineHeight, int skipLines = 0);
    void drawMiniPlayer(const PspVideoYuvFrame* yuvFrame, PspVideoPixelFormat format, const PspVideoStatus& status);
    void rectangle(int x, int y, int w, int h, unsigned color);
    void gradient(int y, int height, unsigned topAlpha, unsigned bottomAlpha);
    int draw(const void* pixels, PspVideoPixelFormat format, const PspVideoStatus& status);
};
}
