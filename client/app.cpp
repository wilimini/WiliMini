#include "app.hpp"
#include "playback.hpp"
#include "ui.hpp"
#include "settings_pages.hpp"
#include "button_icons.hpp"
#include "bitmap_font.hpp"
#include "cover_cache.hpp"
#include "services/playback_error.hpp"
#include "services/stream_json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <utility>

#include <pspiofilemgr.h>
#include <sys/stat.h>
#include <wili_log.h>

#include <nlohmann/json.hpp>

#include "api/wiliwili/bilibili.h"
#include "api/wiliwili/bilibili/api.h"
#include "api/wiliwili/bilibili/result/home_hots_all_result.h"
#include "api/wiliwili/bilibili/result/home_result.h"
#include "api/wiliwili/bilibili/result/search_result.h"
#include "api/wiliwili/bilibili/result/video_detail_result.h"

namespace pspapp {

namespace {

constexpr size_t kGridColumns = 2;
constexpr size_t kPageSize = 6;
constexpr size_t kRecommendPageSize = 12;
constexpr size_t kHotsPageSize = 12;

size_t appendUniqueCards(std::vector<VideoCard>& target, std::vector<VideoCard>& source) {
    size_t added = 0;
    for (auto& card : source) {
        if (card.bvid.empty()) continue;
        const bool exists = std::any_of(target.begin(), target.end(), [&card](const VideoCard& item) {
            return item.bvid == card.bvid;
        });
        if (!exists) {
            target.push_back(std::move(card));
            ++added;
        }
    }
    return added;
}

std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    return value;
}

std::string stripTags(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    bool tag = false;
    for (char c : text) {
        if (c == '<') {
            tag = true;
        } else if (c == '>') {
            tag = false;
        } else if (!tag) {
            out.push_back(c);
        }
    }
    return out;
}

std::string decodeEntities(std::string text) {
    struct Entity { const char* from; const char* to; };
    static constexpr Entity entities[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"},
    };
    for (const auto& entity : entities) {
        size_t position = 0;
        while ((position = text.find(entity.from, position)) != std::string::npos) {
            text.replace(position, std::strlen(entity.from), entity.to);
            position += std::strlen(entity.to);
        }
    }
    return text;
}

std::string cleanTitle(const std::string& title) {
    return trim(decodeEntities(stripTags(title)));
}

std::string normalizePicture(std::string picture, bool thumbnail) {
    if (picture.rfind("//", 0) == 0) picture = "https:" + picture;
    else if (picture.rfind("http://", 0) == 0) picture.replace(0, 7, "https://");
    if (!picture.empty() && picture.find('@') == std::string::npos && thumbnail)
        picture += "@224w_126h_1c.jpg";
    return picture;
}

int parseDurationText(const std::string& text) {
    int total = 0;
    int part = 0;
    bool found = false;
    for (char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            part = part * 10 + (c - '0');
            found = true;
        } else if (c == ':') {
            total = total * 60 + part;
            part = 0;
        }
    }
    if (!found) return 0;
    return total * 60 + part;
}

void prewarmCardGlyphs(const std::vector<VideoCard>& list, int bodySz, bool compactOnly = false) {
    bitmapPrewarmBegin();
    const size_t limit = std::min<size_t>(list.size(), 12);
    for (size_t i = 0; i < limit; ++i) {
        const auto& card = list[i];
        if (!compactOnly) bitmapPrewarmAdd(card.title, bodySz);
        bitmapPrewarmAdd(card.title, 12);
        bitmapPrewarmAdd(card.author, 12);
        if (!card.rcmdReason.empty()) bitmapPrewarmAdd(card.rcmdReason, 12);
    }
    bitmapPrewarmCommit();
}

void prewarmBrowseGlyphs(const BrowsePage& page, int bodySz) {
    bitmapPrewarmBegin();
    bitmapPrewarmAdd(page.title, 16);
    bitmapPrewarmAdd(page.title, bodySz);
    for (const auto& item : page.items) {
        bitmapPrewarmAdd(item.title, bodySz);
        bitmapPrewarmAdd(item.title, 12);
        bitmapPrewarmAdd(item.subtitle, 12);
        bitmapPrewarmAdd(item.badge, 12);
    }
    for (const auto& up : page.upList) {
        bitmapPrewarmAdd(up.title, 12);
    }
    bitmapPrewarmCommit();
}

void prewarmDetailGlyphs(const VideoDetailView& d, int bodySz, bool compactOnly = false) {
    bitmapPrewarmBegin();
    bitmapPrewarmAdd(d.card.title, 12);
    bitmapPrewarmAdd(d.card.author, 12);
    if (!compactOnly) {
        bitmapPrewarmAdd(d.card.title, 16);
        bitmapPrewarmAdd(d.card.title, bodySz);
        bitmapPrewarmAdd(d.card.author, bodySz);
        bitmapPrewarmAdd(d.description, bodySz);
        bitmapPrewarmAdd(d.description, 12);
        for (const auto& p : d.pages) {
            bitmapPrewarmAdd(p.title, bodySz);
            bitmapPrewarmAdd(p.title, 12);
        }
    }
    const size_t relLimit = std::min<size_t>(d.related.size(), 6);
    for (size_t i = 0; i < relLimit; ++i) {
        bitmapPrewarmAdd(d.related[i].title, 12);
        bitmapPrewarmAdd(d.related[i].author, 12);
    }
    bitmapPrewarmCommit();
}

void prewarmCommentGlyphs(const std::vector<CommentItem>& items, int bodySz) {
    bitmapPrewarmBegin();
    for (const auto& item : items) {
        bitmapPrewarmAdd(item.author, bodySz);
        bitmapPrewarmAdd(item.author, 12);
        bitmapPrewarmAdd(item.message, bodySz);
        bitmapPrewarmAdd(item.message, 12);
    }
    bitmapPrewarmCommit();
}

VideoCard fromRecommend(const bilibili::RecommendVideoResult& item) {
    VideoCard card;
    card.bvid = item.bvid;
    card.aid = item.id;
    card.cid = item.cid;
    card.title = cleanTitle(item.title);
    card.author = item.owner.name;
    card.picture = normalizePicture(item.pic, true);
    card.duration = item.duration;
    card.views = static_cast<uint64_t>(item.stat.view);
    card.danmaku = static_cast<uint64_t>(item.stat.danmaku);
    card.pubdate = static_cast<int64_t>(item.pubdate);
    if (!item.rcmd_reason.content.empty()) card.rcmdReason = cleanTitle(item.rcmd_reason.content);
    else if (item.is_followed) card.rcmdReason = "已关注";
    return card;
}

VideoCard fromHots(const bilibili::HotsAllVideoResult& item) {
    VideoCard card;
    card.bvid = item.bvid;
    card.aid = item.aid;
    card.cid = item.cid;
    card.title = cleanTitle(item.title);
    card.author = item.owner.name;
    card.picture = normalizePicture(item.pic, true);
    card.duration = item.duration;
    card.views = static_cast<uint64_t>(item.stat.view);
    card.danmaku = static_cast<uint64_t>(item.stat.danmaku);
    card.pubdate = static_cast<int64_t>(item.pubdate);
    if (!item.rcmd_reason.content.empty()) card.rcmdReason = cleanTitle(item.rcmd_reason.content);
    return card;
}

VideoCard fromSearch(const bilibili::VideoItemSearchResult& item) {
    VideoCard card;
    card.title = cleanTitle(item.title);
    card.picture = normalizePicture(item.cover, true);
    if (item.season_id != 0) {
        card.seasonId = item.season_id;
        card.bvid = "ss" + std::to_string(item.season_id);
        std::string meta;
        auto addPart = [&](const std::string& part) {
            if (part.empty()) return;
            if (!meta.empty()) meta += " · ";
            meta += part;
        };
        addPart(item.season_type_name);
        addPart(item.index_show);
        if (item.media_score.score > 0.0f) {
            char scoreBuf[24];
            std::snprintf(scoreBuf, sizeof(scoreBuf), "%.1f分", item.media_score.score);
            addPart(scoreBuf);
        }
        if (meta.empty()) addPart(item.areas);
        if (meta.empty()) addPart(item.styles);
        card.author = std::move(meta);
        return card;
    }
    card.bvid = item.bvid;
    card.aid = item.aid;
    card.author = item.subtitle;
    card.duration = parseDurationText(item.rightBottomBadge);
    card.views = item.play;
    return card;
}

VideoCard fromLocal(const LocalVideo& item) {
    VideoCard card;
    card.bvid = item.bvid;
    card.aid = item.aid;
    card.cid = item.cid;
    card.title = item.title;
    card.author = item.author;
    card.picture = item.picture;
    card.duration = item.duration;
    card.startMs = item.positionMs;
    return card;
}

LocalVideo makeLocal(const VideoCard& card) {
    LocalVideo local;
    local.bvid = card.bvid;
    local.aid = card.aid;
    local.cid = card.cid;
    local.title = card.title;
    local.author = card.author;
    local.picture = card.picture;
    local.duration = card.duration;
    local.playedAt = static_cast<uint64_t>(std::time(nullptr));
    local.positionMs = card.startMs;
    return local;
}

std::string readFile(const char* path, size_t limit) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return {};
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::rewind(file);
    if (size <= 0 || static_cast<size_t>(size) > limit) {
        std::fclose(file);
        return {};
    }
    std::string text(static_cast<size_t>(size), '\0');
    const size_t read = std::fread(text.data(), 1, text.size(), file);
    std::fclose(file);
    text.resize(read);
    return text;
}

void writeFile(const char* path, const std::string& text) {
    const std::string temporary = std::string(path) + ".part";
    FILE* file = std::fopen(temporary.c_str(), "wb");
    if (!file) return;
    const bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    const bool closed = std::fclose(file) == 0;
    if (ok && closed) {
        std::remove(path);
        std::rename(temporary.c_str(), path);
    } else {
        std::remove(temporary.c_str());
    }
}

std::vector<LocalVideo> loadLocal(const char* path) {
    std::vector<LocalVideo> entries;
    const std::string text = readFile(path, 96 * 1024);
    if (text.empty()) return entries;
    try {
        const auto root = nlohmann::json::parse(text);
        if (!root.is_array()) return entries;
        for (const auto& item : root) {
            LocalVideo entry;
            entry.bvid = item.value("bvid", "");
            entry.aid = item.value("aid", 0ULL);
            entry.cid = item.value("cid", 0ULL);
            entry.title = item.value("title", "");
            entry.author = item.value("author", "");
            entry.picture = item.value("picture", "");
            entry.duration = item.value("duration", 0);
            entry.playedAt = item.value("played_at", 0ULL);
            entry.positionMs = std::max<int64_t>(0, item.value("position_ms", int64_t{0}));
            if (!entry.bvid.empty()) entries.push_back(std::move(entry));
        }
    } catch (...) {
    }
    return entries;
}

void saveLocal(const char* path, const std::vector<LocalVideo>& entries) {
    nlohmann::json root = nlohmann::json::array();
    for (const auto& entry : entries) {
        root.push_back({{"bvid", entry.bvid},
                        {"aid", entry.aid},
                        {"cid", entry.cid},
                        {"title", entry.title},
                        {"author", entry.author},
                        {"picture", entry.picture},
                        {"duration", entry.duration},
                        {"played_at", entry.playedAt},
                        {"position_ms", entry.positionMs}});
    }
    writeFile(path, root.dump());
}

void saveSearchHistory(const std::vector<std::string>& entries) {
    nlohmann::json root = nlohmann::json::array();
    for (const auto& entry : entries) root.push_back(entry);
    writeFile("search-history.json", root.dump());
}

std::vector<std::string> loadSearchHistory() {
    std::vector<std::string> entries;
    const std::string text = readFile("search-history.json", 16 * 1024);
    try {
        const auto root = nlohmann::json::parse(text.empty() ? "[]" : text);
        if (root.is_array()) {
            for (const auto& item : root) {
                if (item.is_string()) entries.push_back(item.get<std::string>());
            }
        }
    } catch (...) {
    }
    return entries;
}

const char* jobLabel(int job) {
    switch (static_cast<int>(job)) {
        case 1: return "载入推荐";
        case 2: return "载入热门";
        case 3: return "搜索视频";
        case 4: return "载入详情";
        case 5: return "载入评论";
        case 6: return "准备在线播放";
        case 7: return "载入热搜";
        case 8:
            return "获取登录二维码";
        case 9:
            return "检查扫码状态";
        case 10:
            return "检查登录状态";
        case 11:
            return "退出本机账号";
        case 13:
            return "载入筛选项";
        default: return "载入";
    }
}

}  // namespace

App* App::workerApp = nullptr;

App::App() = default;

App::~App() {
    if (update_) update_->cancel();
    joinUpdateThread();
    shutdown();
}

int App::workerEntry(SceSize, void*) {
    if (workerApp) {
        try {
            if (workerApp->coverActive_) {
                const auto &cover = workerApp->jobCover_;
                network_error[0] = '\0';
                const uint64_t started = sceKernelGetSystemTimeWide();
                unsigned char *raw = nullptr;
                size_t rawBytes = 0;
                workerApp->stagedCoverBytes_.clear();
                const bool ok = bili_http_download_memory(cover.url.c_str(), &raw, &rawBytes, 320 * 1024) == 0 && raw;
                if (ok) {
                    workerApp->stagedCoverBytes_.assign(raw, raw + rawBytes);
                }
                bili_http_free(raw);
                workerApp->coverSucceeded_ = ok;
                const unsigned ms = static_cast<unsigned>((sceKernelGetSystemTimeWide() - started) / 1000);
                if (workerApp->coverSucceeded_) {
                    WLOG_D(WLC_NET, "cover ok key=%s bytes=%zu ms=%u", cover.key.c_str(), rawBytes, ms);
                } else if (transfer_cancel) {
                    WLOG_D(WLC_NET, "cover cancelled key=%s ms=%u", cover.key.c_str(), ms);
                } else {
                    WLOG_W(WLC_NET, "cover failed key=%s ms=%u error=%s", cover.key.c_str(), ms,
                           network_error[0] ? network_error : "unknown");
                }
            } else workerApp->runJob();
        } catch (const std::bad_alloc &) {
            workerApp->jobTypedError_ = {ErrorDomain::Api, ErrorKind::OutOfMemory,
                                         ErrorOperation::Request};
            workerApp->jobResult_ = -1;
        } catch (const std::exception &) {
            workerApp->jobTypedError_ = {ErrorDomain::Api, ErrorKind::Unknown,
                                         ErrorOperation::Request};
            workerApp->jobResult_ = -1;
        }
    }
    __asm__ volatile("sync" ::: "memory");
    if (workerApp) workerApp->jobFinished_ = true;
    return 0;
}

void App::init() {
    const bool preferencesLoaded = loadPreferences("settings.json", preferences_);
    applyLogPreferences(preferences_);
    applyCpuClockPreference(preferences_);
    hubOpen_ = preferences_.tileHome();
    std::remove("history.json.part");
    if (const SceUID dir = sceIoDopen("cache"); dir >= 0) {
        SceIoDirent entry{};
        const size_t prefixLen = std::strlen(BILI_HTTP_SPILL_PREFIX);
        while (sceIoDread(dir, &entry) > 0) {
            if (FIO_S_ISREG(entry.d_stat.st_mode) &&
                std::strncmp(entry.d_name, BILI_HTTP_SPILL_PREFIX, prefixLen) == 0) {
                std::remove((std::string("cache/") + entry.d_name).c_str());
            }
            std::memset(&entry, 0, sizeof(entry));
        }
        sceIoDclose(dir);
    }
    history_ = loadLocal("history.json");
    later_ = loadLocal("later.json");
    searchHistory_ = loadSearchHistory();
    auto restored = authService_.restore();
    if (restored) {
        authView_ = std::move(restored.value);
        sessionCheckPending_ = authView_.state == AuthState::Restored;
    } else {
        authError_ = restored.error;
        logError("last-error.txt", authError_);
    }
    loadCachedCards();
    prewarmCardGlyphs(recommend_, preferences_.bodySize, preferences_.shellLayout());
    status_ = recommend_.empty() ? "推荐 · 按 " BTN_SQUARE " 搜索，" BTN_TRIANGLE " 刷新" : "缓存首页 · 联网后自动刷新";
#ifdef BILI_UI_FIXTURE
    loadUiFixture();
#endif
    if (!preferencesLoaded) status_ = "设置文件无法读取 · 已使用默认设置";
}

void App::shutdown() {
    stopMusic();
    coverQueue_.clear();
    queuedJob_ = Job::None;
    if (workerStarted_ && worker_ >= 0) {
        transfer_cancel = 1;
        SceUInt timeout = 2000000;
        if (sceKernelWaitThreadEndCB(worker_, &timeout) < 0)
            sceKernelTerminateDeleteThread(worker_);
        else
            sceKernelDeleteThread(worker_);
        worker_ = -1;
        workerStarted_ = false;
    }
    coverActive_ = false;
    bili_finish_playback(&stagedPlayback_);
    stagedPlayback_ = BiliPlayback{};
}

void App::loadCachedCards() {
    BiliHome cached{};
    const std::string text = readFile("cache/home.json", 128 * 1024);
    if (text.empty() || bili_parse_home(text.c_str(), &cached) < 0) return;
    recommend_.clear();
    for (int i = 0; i < cached.count; ++i) {
        const BiliVideo& video = cached.videos[i];
        VideoCard card;
        card.bvid = video.bvid;
        card.cid = static_cast<uint64_t>(video.cid);
        card.title = video.title;
        card.author = video.author;
        card.picture = video.picture;
        card.duration = video.duration;
        card.views = static_cast<uint64_t>(video.views);
        recommend_.push_back(std::move(card));
    }
}

void App::loadDefault() {
    if (root().tab == Tab::Recommend) startRecommend();
    else if (root().tab == Tab::Hots) startHots();
}

void App::refresh() {
    if (screen() == Screen::Browse) { browseRefresh(); return; }
    if (root().tab == Tab::Search && !root().searchError.empty()) {
        startSearch();
        return;
    }
    if (root().tab == Tab::Recommend) {
        if (!recommend_.empty()) ++recommendRefreshSeed_;
        recommendPage_ = 1;
        startRecommend();
    } else if (root().tab == Tab::Hots) {
        hotsPage_ = 1;
        startHots();
    } else if (root().tab == Tab::Search) {
        if (root().searchView == SearchView::Results && !root().query.empty()) {
            searchPage_ = 1;
            startSearch();
        } else if (root().searchView == SearchView::Landing) {
            startJob(Job::SearchTopics);
        }
    } else {
        status_ = root().tab == Tab::Search
            ? "按 " + std::string(preferences_.confirmButton()) + " 输入搜索关键词"
            : "我的 · 历史与稍后观看";
    }
}

void App::retry() {
    if (navigation_.current().playbackFailed) {
        if (screen() == Screen::Detail) startJob(Job::Play);
        else startJob(Job::CommunityPlay);
        return;
    }
    if (screen() == Screen::Detail && !detailState().loaded) {
        jobCard_ = detailState().detail.card;
        startJob(Job::Detail);
        return;
    }
    if (root().tab == Tab::Search && !root().query.empty()) startSearch();
    else refresh();
}

void App::setTab(Tab nextTab) {
    if (busy() || !atTabRoot()) return;
    if (root().tab == Tab::Discover) {
        root().tabSelections[static_cast<int>(Tab::Discover)] = browseState().selection;
        navigation_.pop();
    } else {
        root().tabSelections[static_cast<int>(root().tab)] = root().selection;
    }
    root().tab = nextTab;
    root().selection = root().tabSelections[static_cast<int>(nextTab)];
    navigation_.current().focus = FocusArea::Content;
    root().navigationSelection = nextTab == Tab::Mine ? 2 : 0;
    if (nextTab == Tab::Discover) {
        BrowseRoute page;
        page.page.request = {BrowseKind::Discover};
        page.page.title = browseTitle(BrowseKind::Discover);
        page.selection = root().tabSelections[static_cast<int>(Tab::Discover)];
        pushBrowse(std::move(page));
        browseRefresh();
        return;
    }
    if (nextTab == Tab::Mine) {
        const size_t total = 1 + history_.size() + later_.size();
        root().selection = total ? std::min(root().selection, total - 1) : 0;

        if (history_.empty() && later_.empty()) status_ = "我的 · 暂无本地记录";
        else status_ = "我的 · 历史与稍后观看";
        return;
    }

    if (nextTab == Tab::Search && root().searchView != SearchView::Results) {
        const size_t count = root().searchView == SearchView::History ? searchHistory_.size() : 2 + root().searchTopics.size();
        root().selection = count ? std::min(root().selection, count - 1) : 0;
        status_ = "搜索 · " BTN_SQUARE " 输入关键词";
        if (root().searchView == SearchView::Landing && root().searchTopics.empty()) startJob(Job::SearchTopics);
        return;
    }
    const auto& list = activeCards();
    root().selection = list.empty() ? 0 : std::min(root().selection, list.size() - 1);
    if (list.empty()) {
        if (nextTab == Tab::Search)
            status_ = "搜索 · 按 " + std::string(preferences_.confirmButton()) + " 打开系统键盘";
        else
            loadDefault();
    } else {
        status_ = nextTab == Tab::Search ? "搜索结果" : nextTab == Tab::Hots ? "热门" : "推荐";
    }
}

bool App::atTabRoot() const {
    return navigation_.size() == 1 ||
           (navigation_.size() == 2 && root().tab == Tab::Discover &&
            hasBrowse() && browseState().page.request.kind == BrowseKind::Discover);
}

void App::shoulder(int direction) {
    if (screen() == Screen::Music) {
        musicKey(direction > 0 ? MusicKey::Next : MusicKey::Previous);
        return;
    }
    if (screen() == Screen::Home && root().tab == Tab::Search && root().searchView == SearchView::Results) {
        switchSearchType(direction);
        return;
    }
    if (atTabRoot()) switchTab(direction);
    else if (screen() == Screen::Browse) {
        if (busy()) return;
        const auto kind = browseState().page.request.kind;
        if ((kind == BrowseKind::VideoCollection || kind == BrowseKind::VideoActions) &&
            direction > 0) {
            back();
            return;
        }
        if (kind == BrowseKind::Season) {
            auto &frame = browseState();
            for (size_t i = 0; i < frame.page.items.size(); ++i)
                if ((direction > 0 && frame.page.items[i].next.kind == BrowseKind::Text) ||
                    (direction < 0 && frame.page.items[i].next.kind == BrowseKind::Episode)) {
                    frame.selection = i;
                    return;
                }
            return;
        }
#if BILI_EXTENDED_FEATURES
        auto &frame = browseState();
        if (frame.pgcFilter.open) {
            pgcFilterSwitchTab(direction);
            return;
        }
        if ((frame.page.request.kind == BrowseKind::Bangumi ||
             frame.page.request.kind == BrowseKind::Cinema) &&
            frame.page.pgcModules.size() > 1) {
            pgcSwitchModule(direction);
            return;
        }
#endif
    } else if (screen() == Screen::Comments) {
        if (!busy() && !commentMenuOpen() && direction < 0) back();
    } else if (screen() == Screen::Detail) {
        if (direction > 0) requestComments();
        else if (!busy()) {
            if (!detailState().detail.collection.episodes.empty()) openVideoCollection();
            else openVideoActions();
        }
    }
}

void App::switchTab(int direction) {
    if (!atTabRoot()) return;
    static const Tab order[] = {Tab::Recommend, Tab::Hots, Tab::Search, Tab::Discover, Tab::Mine};
    int index = 0;
    while (index < 5 && order[index] != root().tab) ++index;
    setTab(order[(index + (direction > 0 ? 1 : 4)) % 5]);
}

std::vector<VideoCard>& App::activeCards() {
    if (root().tab == Tab::Hots) return hots_;
    if (root().tab == Tab::Search) return search_;
    return recommend_;
}

const std::vector<VideoCard>& App::activeCards() const {
    if (root().tab == Tab::Hots) return hots_;
    if (root().tab == Tab::Search) return search_;
    return recommend_;
}

const std::vector<VideoCard>& App::cards() const { return activeCards(); }

int App::page() const {
    if (screen() != Screen::Home) return 1;
    return static_cast<int>(root().selection / kPageSize) + 1;
}

bool App::hasMore() const {
    if (root().tab == Tab::Hots) return hotsHasMore_;
    if (root().tab == Tab::Search) return searchHasMore_;
    return recommendHasMore_;
}

void App::moveSelection(int dx, int dy) {
    if (screen() == Screen::Browse) { browseMove(dx, dy); return; }
    if (utilityPage()) {
        if (screen() == Screen::Settings) {
            auto &settings = navigation_.get<SettingsRoute>();
            if (dy) {
                settings.selection = static_cast<size_t>(std::max(0, std::min(
                    static_cast<int>(SettingItem::Count) - 1,
                    static_cast<int>(settings.selection) + dy)));
                if (settings.selection < settings.scroll) settings.scroll = settings.selection;
                else if (settings.selection >= settings.scroll + settingsVisibleRows)
                    settings.scroll = settings.selection - settingsVisibleRows + 1;
            }
            else if (dx && settings.selection < static_cast<size_t>(SettingItem::Wifi)) changeSetting(dx);
        } else if (screen() == Screen::Update && dx) {
            changeUpdateChannel();
        } else if (screen() == Screen::Licenses && (dy || dx)) {
            auto &selected = navigation_.get<LicensesRoute>().selection;
            const int step = dy ? dy : dx * static_cast<int>(settingsLicensesPerPage);
            selected = static_cast<size_t>(std::max(0, std::min(static_cast<int>(settingsLicenseCount) - 1,
                                                             static_cast<int>(selected) + step)));
        } else if (screen() == Screen::LicenseText && dy) {
            auto &page = navigation_.get<LicenseTextRoute>();
            page.scroll = std::max(0, std::min(page.scrollLimit, page.scroll + dy * (preferences_.bodySize + 4)));
        }
        return;
    }
    if (screen() == Screen::Home || screen() == Screen::Mine) {
        if (navigation_.current().focus == FocusArea::Navigation) {
            if (dy) root().navigationSelection = (root().navigationSelection + (dy > 0 ? 1 : 4)) % 5;
            if (dx > 0) navigation_.current().focus = FocusArea::Content;
            return;
        }
        if (navigation_.current().focus == FocusArea::Categories) {
            if (dy > 0) navigation_.current().focus = FocusArea::Content;
            else if (dx < 0 && root().tab == Tab::Recommend) navigation_.current().focus = FocusArea::Navigation;
            else if (dx) {
                int category = (static_cast<int>(root().tab) + dx + 4) % 4;
                if (category == 3) { setTab(Tab::Discover); return; }
                setTab(static_cast<Tab>(category));
                navigation_.current().focus = root().tab == Tab::Search ? FocusArea::Content : FocusArea::Categories;
            }
            return;
        }
        // Tiles style: the Mine grid handles LEFT itself (right column to left column), so only
        // its left edge falls through here.
        const bool mineGrid = screen() == Screen::Mine && preferences_.homeStyle == HomeStyle::Tiles;
        const size_t gridCols = homeColumns();
        if (dx < 0 && !mineGrid && (screen() == Screen::Mine || root().tab == Tab::Search || root().selection % gridCols == 0)) {
            if (preferences_.tileHome()) return;  // the tile theme has no sidebar; back returns to the tiles
            navigation_.current().focus = FocusArea::Navigation;
            root().navigationSelection = root().tab == Tab::Mine ? 2 : 0;
            return;
        }
        if (screen() == Screen::Home && root().tab != Tab::Search && dy < 0 &&
            root().selection < gridCols) {
            if (loadPrevPage()) return;
            navigation_.current().focus = FocusArea::Categories;
            return;
        }
    }
    if (screen() == Screen::Home && root().tab == Tab::Search) {
        const size_t total = root().searchView == SearchView::Landing ? 2 + root().searchTopics.size() :
                             root().searchView == SearchView::History ? searchHistory_.size() : search_.size();
        if (!total) return;
        // Tiles style: search results are a two-column grid like the home tab.
        const bool grid = preferences_.homeStyle == HomeStyle::Tiles && root().searchView == SearchView::Results;
        if (root().searchView == SearchView::Results && dy < 0 &&
            root().selection < (grid ? kGridColumns : 1) && searchWindow_.canStepBack()) {
            if (loadPrevPage()) return;
        }
        int value = static_cast<int>(root().selection) + (grid ? dx + dy * static_cast<int>(kGridColumns) : dy);
        if (grid && dx > 0 && root().selection % kGridColumns == kGridColumns - 1) value = static_cast<int>(root().selection);
        if (grid && dx < 0 && root().selection % kGridColumns == 0) value = static_cast<int>(root().selection);
        value = std::max(0, std::min(value, static_cast<int>(total) - 1));
        root().selection = static_cast<size_t>(value);
        if (root().searchView == SearchView::Results && dy > 0 &&
            root().selection + (grid ? kGridColumns : 1) >= total && hasMore()) loadNextPage();
        return;
    }
    if (screen() == Screen::Comments) {
        scrollComments((dy ? dy : dx) * 18);
        return;
    }
    if (screen() == Screen::Detail) {
        auto& state = detailState();
        if (preferences_.shellLayout()) {
            if (dx != 0) {
                state.action = std::max(0, std::min(4, state.action + dx));
                state.likeHolding = false;
                state.likeHoldPct = 0;
                return;
            }
            if (dy != 0 && !state.detail.pages.empty()) {
                int value = static_cast<int>(state.part) + dy;
                if (value < 0) value = 0;
                if (value >= static_cast<int>(state.detail.pages.size())) value = static_cast<int>(state.detail.pages.size()) - 1;
                state.part = static_cast<size_t>(value);
            }
            return;
        }
        const bool hasRelated = !state.detail.related.empty();
        if (hasRelated && dx > 0) {
            state.relatedFocus = true;
            return;
        }
        if (hasRelated && dx < 0) {
            state.relatedFocus = false;
            return;
        }
        if (hasRelated && (state.relatedFocus || state.detail.pages.size() <= 1)) {
            if (dy != 0) {
                state.relatedFocus = true;
                int value = static_cast<int>(state.relatedSelection) + dy;
                value = std::max(0, std::min(value, static_cast<int>(state.detail.related.size()) - 1));
                state.relatedSelection = static_cast<size_t>(value);
            }
            return;
        }
        if (state.detail.pages.empty()) return;
        int value = static_cast<int>(state.part) + dx + dy;
        if (value < 0) value = 0;
        if (value >= static_cast<int>(state.detail.pages.size())) value = static_cast<int>(state.detail.pages.size()) - 1;
        state.part = static_cast<size_t>(value);
        return;
    }
    if (screen() == Screen::Mine) {
        size_t total = 1 + history_.size() + later_.size();
        if (!total) return;
        if (preferences_.homeStyle == HomeStyle::Tiles) {
            // Tiles style: the account tile is row 0, local records follow in a two-column grid.
            const int at = static_cast<int>(root().selection), last = static_cast<int>(total) - 1;
            int target = at;
            if (at == 0) { if (dy > 0 || dx > 0) target = 1; }
            else if (dx < 0 && (at - 1) % 2 == 1) target = at - 1;
            else if (dx > 0 && (at - 1) % 2 == 0) target = at + 1 <= last ? at + 1 : at;
            else if (dy < 0) target = at - 1 < 2 ? 0 : at - 2;
            else if (dy > 0) target = at + 2 <= last ? at + 2 : at;
            root().selection = static_cast<size_t>(std::max(0, std::min(target, last)));
            return;
        }
        int value = static_cast<int>(root().selection) + dx + dy;
        if (value < 0) value = 0;
        if (value >= static_cast<int>(total)) value = static_cast<int>(total) - 1;
        root().selection = static_cast<size_t>(value);
        return;
    }
    const auto& list = activeCards();
    if (list.empty()) return;
    const int columns = static_cast<int>(homeColumns());
    int value = static_cast<int>(root().selection);
    if (dx < 0 && value % columns != 0) --value;
    if (dx > 0 && value % columns != columns - 1 && value + 1 < static_cast<int>(list.size())) ++value;
    if (dy < 0 && value >= columns) value -= columns;
    if (dy > 0 && value + columns < static_cast<int>(list.size())) value += columns;
    root().selection = static_cast<size_t>(value);
    if (dy > 0 && value + columns >= static_cast<int>(list.size()) && hasMore())
        loadNextPage();
}

void App::activate() {
    if (busy() || playbackReady_) return;
    if (screen() == Screen::Browse) { browseActivate(); return; }
    if (navigation_.current().focus == FocusArea::Navigation) {
        if (root().navigationSelection == 1) openBrowse({BrowseKind::DynamicFeed});
        else if (root().navigationSelection == 3) openBrowse({BrowseKind::Inbox});
        else if (root().navigationSelection == 4) openSettings();
        else setTab(root().navigationSelection == 2 ? Tab::Mine : Tab::Recommend);
        return;
    }
    if (utilityPage()) {
        activateUtility();
        return;
    }
    if (navigation_.current().focus == FocusArea::Categories) {
        navigation_.current().focus = FocusArea::Content;
        return;
    }
    if (screen() == Screen::Detail) {
        if (preferences_.shellLayout()) {
            const int act = detailState().action;
            if (act == 1) return; // Handled by short-press / long-press hold in updateDetailLikeHold().
            if (act == 2 || act == 3) {
                openVideoActions();
                return;
            }
            if (act == 4) {
                startMusic();
                return;
            }
            requestPlayback(false, false);
            return;
        }
        if (detailState().relatedFocus &&
            detailState().relatedSelection < detailState().detail.related.size()) {
            openRelatedVideo(detailState().relatedSelection);
            return;
        }
        requestPlayback(false, false);
        return;
    }
    if (screen() == Screen::Mine) {
        if (root().selection == 0) {
            openLogin();
            return;
        }
        const size_t localSelection = root().selection - 1;
        if (localSelection < history_.size()) {
            const VideoCard card = fromLocal(history_[localSelection]);
            startDetail(card);
        } else if (localSelection - history_.size() < later_.size()) {
            const VideoCard card = fromLocal(later_[localSelection - history_.size()]);
            startDetail(card);
        }
        return;
    }
    if (screen() == Screen::Home && root().tab == Tab::Search && root().searchView != SearchView::Results) {
        if (root().searchView == SearchView::History) {
            if (root().selection < searchHistory_.size()) search(searchHistory_[root().selection]);
        } else if (root().selection == 1) {
            root().searchLandingSelection = root().selection;
            root().searchView = SearchView::History;
            root().selection = 0;
            status_ = "搜索历史 · " + std::string(preferences_.confirmButton()) + " 搜索 · " BTN_TRIANGLE " 删除当前项";
        } else if (root().selection >= 2 && root().selection - 2 < root().searchTopics.size()) {
            root().searchLandingSelection = root().selection;
            search(root().searchTopics[root().selection - 2].keyword);
        }
        return;
    }
    const auto& list = activeCards();
    if (root().selection < list.size()) {
        const auto& card = list[root().selection];
        if (card.seasonId != 0) openBrowse({BrowseKind::Season, std::to_string(card.seasonId), card.title});
        else startDetail(card);
    } else if (root().tab == Tab::Search) {
        status_ = "按 " + std::string(preferences_.confirmButton()) + " 打开系统键盘输入关键词";
    }
}

void App::openLogin() {
    if (busy())
        return;
    navigation_.push<LoginRoute>();
    navigation_.current().focus = FocusArea::Content;
    authError_ = {};
    if (authView_.state != AuthState::SignedIn && authView_.state != AuthState::Restored)
        refreshLogin();
    else {
        sessionCheckPending_ = false;
        startJob(Job::AuthCheck);
    }
}
void App::refreshLogin() {
    if (busy()) {
        loginRefreshPending_ = true;
        transfer_cancel = 1;
        return;
    }
    sessionCheckPending_ = false;
    authError_ = {};
    authPollAt_ = 0;
    if (authView_.state == AuthState::SignedIn || authView_.state == AuthState::Restored)
        startJob(Job::AuthCheck);
    else {
        authView_.key.clear();
        authView_.qr.clear();
        authView_.qrSize = 0;
        startJob(Job::AuthGenerate);
    }
}
void App::logout() {
    if (busy())
        return;
    sessionCheckPending_ = false;
    startJob(Job::AuthLogout);
}
void App::cancelRequest() {
    transfer_cancel = 1;
    if (coverActive_ && queuedJob_ != Job::None) {
        queuedJob_ = Job::None;
        busy_ = false;
        coverDirty_ = true;
        status_ = "已取消";
    }
}

void App::back() {
    if (screen() == Screen::Music) {
        stopMusic();
        navigation_.pop();
        coverDirty_ = true;
        status_ = "已返回";
        return;
    }
    if (screen() == Screen::Update && updateBusy()) {
        cancelUpdate(); // stay on the page until the worker stops
        status_ = "正在取消更新…";
        return;
    }
    if (busy()) {
        // Cancel on the worker first; release this route only after joinJob().
        pendingBack_ = true;
        pendingAction_ = PendingAction::None;
        loginRefreshPending_ = false;
        transfer_cancel = 1;
        if (queuedJob_ != Job::None) {
            queuedJob_ = Job::None;
            if (coverActive_) {
                busy_ = false;
                pendingBack_ = false;
                back();
            }
        }
        return;
    }
    if (screen() == Screen::Browse && browseState().confirmingDelete) {
        browseState().confirmingDelete = false;
        status_ = "已取消删除";
        return;
    }
#if BILI_EXTENDED_FEATURES
    if (screen() == Screen::Browse && browseState().pgcFilter.open) {
        pgcFilterCloseOverlay();
        return;
    }
#endif
    if (screen() == Screen::Login) {
        authView_.key.clear();
        authView_.qr.clear();
        authView_.qrSize = 0;
        if (authView_.state == AuthState::WaitingScan ||
            authView_.state == AuthState::WaitingConfirm || authView_.state == AuthState::QrExpired)
            authView_.state =
                sessions_.current().valid() ? AuthState::Restored : AuthState::SignedOut;
        if (sessions_.current().valid() && authView_.state != AuthState::SignedIn) {
            authView_ = {};
            authView_.state = AuthState::Restored;
            authView_.mid = sessions_.current().mid;
            sessionCheckPending_ = true;
        } else if (!sessions_.current().valid() && (authView_.state == AuthState::SignedIn ||
                                                    authView_.state == AuthState::Restored))
            authView_ = {};
        navigation_.pop();
        status_ = "已返回";
        if (communityLoginPending_) {
            communityLoginPending_ = false;
            if (hasBrowse()) browseRefresh();
        }
        return;
    }
    if (navigation_.current().focus != FocusArea::Content) {
        navigation_.current().focus = FocusArea::Content;
        return;
    }
    communityInputPending_ = false;
    if (atTabRoot() && root().tab == Tab::Discover) {
        setTab(Tab::Recommend);
        if (preferences_.tileHome()) openHub();
        return;
    }
    if (navigation_.pop()) {
        coverDirty_ = true;
        status_ = "已返回";
        if (screen() == Screen::Detail && detailState().loaded &&
            !detailState().detail.card.bvid.empty() && !navigation_.current().playbackFailed) {
            requestPlayback(false, true);
        }
    } else if (screen() == Screen::Mine) {
        setTab(Tab::Recommend);
        if (preferences_.tileHome()) openHub();
    } else if (root().tab == Tab::Search && root().searchView != SearchView::Landing) {
        root().searchView = SearchView::Landing;
        root().selection = std::min(root().searchLandingSelection, root().searchTopics.size() + 1);
        status_ = "搜索 · " BTN_SQUARE " 输入关键词";
    } else if (root().tab == Tab::Search) {
        setTab(Tab::Recommend);
        if (preferences_.tileHome()) openHub();
    } else if (preferences_.tileHome()) {
        openHub();
    }
}

void App::openHub() {
    hubOpen_ = true;
    navigation_.current().focus = FocusArea::Content;
}

void App::openCloudContent() {
    if (busy() || playbackReady_ || tileLaunching()) return;
    openBrowse({BrowseKind::Personal});
}

void App::tileMove(int dx, int dy) {
    hubSelection_ = tileNeighbor(hubSelection_, dx, dy);
}

void App::tileActivate() {
    if (busy() || playbackReady_ || !tileHubVisible() || tileLaunching() ||
        hubSelection_ < 0 || hubSelection_ >= kTileCount) return;
    hubLaunchAt_ = sceKernelGetSystemTimeWide();
}

int App::tileLaunchMs() const {
    if (!tileLaunching()) return -1;
    return static_cast<int>((sceKernelGetSystemTimeWide() - hubLaunchAt_) / 1000);
}

void App::tileFinishLaunch() {
    hubLaunchAt_ = 0;
    if (busy() || playbackReady_ || !tileHubVisible()) return;
    switch (kTiles[hubSelection_].id) {
        // Tabs replace the hub; child pages sit on top of it and pop back to it.
        case TileId::Recommend: hubOpen_ = false; setTab(Tab::Recommend); break;
        case TileId::Hots: hubOpen_ = false; setTab(Tab::Hots); break;
        case TileId::Search: hubOpen_ = false; setTab(Tab::Search); break;
        case TileId::Discover: hubOpen_ = false; setTab(Tab::Discover); break;
        case TileId::Mine: hubOpen_ = false; setTab(Tab::Mine); break;
        case TileId::Dynamic: openBrowse({BrowseKind::DynamicFeed}); break;
        case TileId::Inbox: openBrowse({BrowseKind::Inbox}); break;
        case TileId::Settings: openSettings(); break;
    }
}

// Back face of a live tile, built from data already in memory (no network access).
bool App::tileLive(TileId tile, std::string& big, std::string& small) const {
    switch (tile) {
        case TileId::Recommend:
            if (recommend_.empty()) return false;
            big = std::to_string(recommend_.size());
            small = text(TextId::tile_live_loaded, preferences_.locale);
            return true;
        case TileId::Hots:
            if (hots_.empty()) return false;
            big = "#1";
            small = hots_.front().title;
            return true;
        case TileId::Mine:
            big = std::to_string(history_.size());
            small = formatText(TextId::tile_mine_summary, preferences_.locale,
                               {{"history", std::to_string(history_.size())},
                                {"later", std::to_string(later_.size())}});
            return true;
        default: return false;
    }
}

std::string App::tileSubtitle(TileId tile) const {
    switch (tile) {
        case TileId::Recommend: return recommend_.empty() ? std::string() : recommend_.front().title;
        case TileId::Hots: return hots_.empty() ? std::string() : hots_.front().title;
        case TileId::Mine:
            return formatText(TextId::tile_mine_summary, preferences_.locale,
                              {{"history", std::to_string(history_.size())},
                               {"later", std::to_string(later_.size())}});
        default: return {};
    }
}

void App::search(const std::string& keyword) {
    if (busy()) return;
    const std::string nextQuery = trim(keyword);
    if (nextQuery.empty()) return;
    if (root().tab == Tab::Search && root().searchView == SearchView::Landing) root().searchLandingSelection = root().selection;
    if (root().tab != Tab::Search) root().tabSelections[static_cast<int>(root().tab)] = root().selection;
    if (root().query != nextQuery) {
        search_.clear();
        searchWindow_.clear();
    }
    ++searchGeneration_;
    root().query = nextQuery;
    root().searchView = SearchView::Results;
    navigation_.current().focus = FocusArea::Content;
    searchHistory_.erase(std::remove(searchHistory_.begin(), searchHistory_.end(), root().query), searchHistory_.end());
    searchHistory_.insert(searchHistory_.begin(), root().query);
    if (searchHistory_.size() > 8) searchHistory_.resize(8);
    saveSearchHistory();
    root().tab = Tab::Search;

    root().selection = 0;
    searchPage_ = 1;
    startSearch();
}

void App::switchSearchType(int direction) {
    if (busy() || root().tab != Tab::Search || root().searchView != SearchView::Results || root().query.empty())
        return;
    const int cur = static_cast<int>(root().searchType);
    const int next = (cur + 3 + (direction > 0 ? 1 : -1)) % 3;
    if (next == cur) return;
    root().searchType = static_cast<SearchType>(next);
    search_.clear();
    searchWindow_.clear();
    ++searchGeneration_;
    root().selection = 0;
    searchPage_ = 1;
    coverDirty_ = true;
    startSearch();
}

bool App::searchInputSelected() const {
    return root().tab == Tab::Search && screen() == Screen::Home && navigation_.current().focus == FocusArea::Content &&
           root().searchView == SearchView::Landing && root().selection == 0;
}

void App::removeSearchHistory() {
    if (busy() || root().tab != Tab::Search || root().searchView != SearchView::History || root().selection >= searchHistory_.size()) return;
    searchHistory_.erase(searchHistory_.begin() + root().selection);
    root().selection = searchHistory_.empty() ? 0 : std::min(root().selection, searchHistory_.size() - 1);
    saveSearchHistory();
    status_ = "已删除这条搜索历史";
}

void App::requestComments() {
    if (!navigation_.find<DetailRoute>() || !detailState().loaded || detailState().detail.card.aid == 0) return;
    if (busy()) {
        if (screen() == Screen::Detail && job_ != Job::Comments) {
            pendingAction_ = PendingAction::Comments;
            status_ = "评论已排队 · 当前任务结束后加载";
        }
        return;
    }
    if (screen() != Screen::Comments) navigation_.push<CommentsRoute>();
    jobCommentNext_ = 0;
    jobDirection_ = PageDirection::Replace;
    commentsState().items.clear();
    commentsState().window.clear();
    ++commentsState().contentVersion;
    commentsState().next = 0;
    commentsState().end = false;
    commentsState().scroll = 0;
    commentsState().selected = 0;
    startComments();
}

void App::loadMoreComments() {
    if (commentsState().end || commentsState().next <= 0 || detailState().detail.card.aid == 0) return;
    if (busy()) {
        if (screen() == Screen::Comments && job_ != Job::Comments) {
            pendingAction_ = PendingAction::MoreComments;
            status_ = "更多评论已排队";
        }
        return;
    }
    jobCommentNext_ = commentsState().next;
    jobDirection_ = PageDirection::Forward;
    startComments();
}

void App::loadPrevComments() {
    if (busy() || screen() != Screen::Comments || detailState().detail.card.aid == 0) return;
    const PageCursor* prev = commentsState().window.prevRequest();
    if (!prev) return;
    jobCommentNext_ = prev->next;
    jobDirection_ = PageDirection::Backward;
    startComments();
}

void App::scrollComments(int amount) {
    const int maxScroll = commentsState().scrollLimit;
    commentsState().scroll += amount;
    if (commentsState().scroll < 0) commentsState().scroll = 0;
    if (commentsState().scroll > maxScroll) commentsState().scroll = maxScroll;
}

void App::toggleLater() {
    if (detailState().detail.card.bvid.empty()) return;
    auto found = std::find_if(later_.begin(), later_.end(), [this](const LocalVideo& item) {
        return item.bvid == detailState().detail.card.bvid;
    });
    if (found == later_.end()) {
        later_.insert(later_.begin(), makeLocal(detailState().detail.card));
        if (later_.size() > 20) later_.resize(20);
        status_ = "已加入稍后观看";
    } else {
        later_.erase(found);
        status_ = "已从稍后观看移除";
    }
    saveLater();
}

bool App::currentIsLater() const {
    return std::any_of(later_.begin(), later_.end(), [this](const LocalVideo& item) {
        return item.bvid == detailState().detail.card.bvid;
    });
}

const VideoDetailView* App::parentDetail() const {
    const auto& entries = navigation_.entries();
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        if (const auto* page = std::get_if<DetailRoute>(&it->state)) return &page->detail;
    }
    return nullptr;
}

VideoCard App::selectedDetailCard() const {
    const auto &page = detailState();
    VideoCard card = page.detail.card;
    if (page.part < page.detail.pages.size()) {
        const auto &part = page.detail.pages[page.part];
        if (card.cid != part.cid) card.startMs = 0;
        card.cid = part.cid;
        card.duration = part.duration;
        if (!part.title.empty()) card.title = part.title;
    }
    return card;
}

const std::vector<MusicTrack>& App::musicTracks() const {
    static const std::vector<MusicTrack> none;
    return music_ ? music_->tracks() : none;
}

void App::startMusic() {
    if (screen() != Screen::Detail || !detailState().loaded || busy() || playbackReady_ || music_ ||
        detailState().detail.card.bvid.empty()) return;
    const auto &page = detailState();
    std::vector<MusicTrack> tracks;
    for (const auto &part : page.detail.pages) tracks.push_back({part.cid, part.title, part.duration});
    size_t start = page.part < tracks.size() ? page.part : 0;
    if (tracks.empty()) {
        const VideoCard card = selectedDetailCard();
        tracks.push_back({card.cid, card.title, card.duration});
    }
    if (!tracks[start].cid) {
        status_ = "无法播放音频";
        return;
    }
    MusicSession::Source source;
    source.bvid = page.detail.card.bvid;
    source.aid = page.detail.card.aid;
    music_ = std::make_unique<MusicSession>(std::move(source), std::move(tracks), start,
                                            static_cast<RepeatMode>(preferences_.musicRepeat));
    if (!music_->start()) {
        music_.reset();
        status_ = "无法启动音乐模式";
        return;
    }
    auto &route = navigation_.push<MusicRoute>();
    route.queueFocus = start;
    coverDirty_ = true;
}

void App::stopMusic() {
    if (!music_) return;
    Preferences next = preferences_;
    next.musicRepeat = static_cast<int>(music_->view().repeat);
    music_.reset();  // joins the worker; the audio engine and both sources are closed
    if (next.musicRepeat != preferences_.musicRepeat &&
        savePreferences("settings.json", next))
        preferences_ = next;
}

void App::musicKey(MusicKey key) {
    if (!music_ || screen() != Screen::Music) return;
    auto &route = navigation_.get<MusicRoute>();
    const MusicView view = music_->view();
    const size_t count = music_->tracks().size();
    switch (key) {
    case MusicKey::Confirm:
        if (route.panel == MusicPanel::Queue) {
            music_->jump(route.queueFocus);
            route.panel = MusicPanel::Controls;
        } else music_->togglePause();
        break;
    case MusicKey::Previous:
        music_->previous();
        if (route.panel == MusicPanel::Queue) route.queueFocus = music_->view().index;
        break;
    case MusicKey::Next:
        music_->next();
        if (route.panel == MusicPanel::Queue) route.queueFocus = music_->view().index;
        break;
    case MusicKey::SeekBack:
        if (route.panel != MusicPanel::Queue) music_->seekBy(-10000);
        break;
    case MusicKey::SeekForward:
        if (route.panel != MusicPanel::Queue) music_->seekBy(10000);
        break;
    case MusicKey::Up:
        if (route.panel == MusicPanel::Queue) { if (route.queueFocus > 0) --route.queueFocus; }
        else if (route.panel == MusicPanel::Lyrics) music_->cycleLyricTrack();
        break;
    case MusicKey::Down:
        if (route.panel == MusicPanel::Queue) { if (route.queueFocus + 1 < count) ++route.queueFocus; }
        else if (route.panel == MusicPanel::Lyrics) music_->cycleLyricTrack();
        break;
    case MusicKey::Repeat: music_->cycleRepeat(); break;
    case MusicKey::Queue:
        if (count < 2) break;  // one part: nothing to queue
        if (route.panel == MusicPanel::Queue) route.panel = MusicPanel::Controls;
        else { route.panel = MusicPanel::Queue; route.queueFocus = view.index; }
        break;
    case MusicKey::Lyrics:
        if (route.panel == MusicPanel::Lyrics) route.panel = MusicPanel::Controls;
        else if (view.lyrics) route.panel = MusicPanel::Lyrics;
        break;
    }
}

void App::requestPlayback(bool fromStart, bool inDetail) {
    if (busy() || !detailState().loaded || detailState().detail.card.bvid.empty()) return;
    playbackPaused_ = false;
    playbackInDetail_ = inDetail;
    playbackAllowMiniReturn_ = (screen() == Screen::Detail);
    VideoCard card = selectedDetailCard();
    if (fromStart || (card.duration > 0 && card.startMs >= card.duration * 1000LL)) card.startMs = 0;
    startPlay(card);
}

void App::openRelatedVideo(size_t index) {
    if (busy() || playbackReady_ || screen() != Screen::Detail) return;
    if (index >= detailState().detail.related.size()) return;
    VideoCard card = detailState().detail.related[index];
    if (card.bvid.empty()) return;
    // Replace the top Detail route in-place so hopping across related videos
    // never grows the navigation stack unboundedly.
    auto& page = detailState();
    page = DetailRoute{};
    page.detail.card = card;
    navigation_.current().playbackFailed = false;
    navigation_.current().error = {};
    jobCard_ = card;
    startJob(Job::Detail);
}

void App::rememberHistory(const VideoCard& card) {
    auto found = std::find_if(history_.begin(), history_.end(), [&card](const LocalVideo& item) {
        return item.bvid == card.bvid && item.cid == card.cid;
    });
    if (found != history_.end()) history_.erase(found);
    history_.insert(history_.begin(), makeLocal(card));
    if (history_.size() > 20) history_.resize(20);
    saveHistory();
}

void App::saveHistory() { saveLocal("history.json", history_); }
void App::saveLater() { saveLocal("later.json", later_); }
void App::saveSearchHistory() { pspapp::saveSearchHistory(searchHistory_); }

void App::startRecommend() {
    jobPage_ = recommendPage_;
    jobDirection_ = jobPage_ <= 1 ? PageDirection::Replace : PageDirection::Forward;
    startJob(Job::Recommend);
}

void App::startHots() {
    jobPage_ = hotsPage_;
    jobDirection_ = jobPage_ <= 1 ? PageDirection::Replace : PageDirection::Forward;
    startJob(Job::Hots);
}

void App::startSearch() {
    root().searchError.clear();
    jobSearchGeneration_ = searchGeneration_;
    jobPage_ = searchPage_;
    jobQuery_ = root().query;
    jobSearchType_ = root().searchType;
    jobDirection_ = jobPage_ <= 1 ? PageDirection::Replace : PageDirection::Forward;
    startJob(Job::Search);
}

bool App::startPrefetchIfWanted() {
    // Start loading the next page while the reader is still a few rows away from the end.
    constexpr size_t kLookahead = 6;
    if (busy_ || queuedJob_ != Job::None || playbackReady_ || !network_ready() ||
        tileHubVisible() || tileLaunching() || navigation_.current().playbackFailed ||
        navigation_.current().error)
        return false;
    if (static_cast<uint64_t>(sceKernelGetSystemTimeWide()) < prefetchRetryAt_) return false;
    Job job = Job::None;
    if (screen() == Screen::Home) {
        const Tab tab = root().tab;
        if (tab == Tab::Mine || !hasMore()) return false;
        if (tab == Tab::Search && (root().searchView != SearchView::Results || root().query.empty()))
            return false;
        const size_t total = cards().size();
        if (!total || root().selection + kLookahead < total) return false;
        if (tab == Tab::Search) {
            job = Job::Search;
            pfPage_ = searchPage_;
            pfQuery_ = root().query;
            pfSearchType_ = root().searchType;
            pfGeneration_ = searchGeneration_;
        } else if (tab == Tab::Hots) {
            job = Job::Hots;
            pfPage_ = hotsPage_;
        } else {
            job = Job::Recommend;
            pfPage_ = recommendPage_;
        }
        if (job != Job::Search && pfPage_ < 2) return false;
    } else if (screen() == Screen::Browse && hasBrowse()) {
        const auto &frame = browseState();
        if (pgcFilterOpen() || frame.error || !frame.page.hasMore || frame.page.items.empty() ||
            frame.selection + kLookahead < frame.page.items.size())
            return false;
        job = Job::Browse;
        pfBrowse_ = frame.page.request;
        ++pfBrowse_.page;
        pfBrowse_.cursor = frame.page.nextCursor;
        if (pfBrowse_.kind == BrowseKind::Notifications || pfBrowse_.kind == BrowseKind::History)
            pfBrowse_.aux = frame.page.nextAux;
        pfBrowseCursor_ = {pfBrowse_.page, pfBrowse_.cursor, pfBrowse_.aux, 0, true};
    } else {
        return false;
    }
    if (coverActive_) return false;
    prefetch_ = true;
    prefetchPromoted_ = false;
    startJob(job);
    if (!busy_) prefetch_ = false;
    return busy_;
}

void App::finishPrefetch() {
    const bool promoted = prefetchPromoted_;
    const bool cancelled = transfer_cancel != 0;
    bool ok = jobResult_ == 0 && !cancelled && navigation_.contains(jobRouteId_);
    // Browse pages only append while their own page is still on top.
    if (ok && job_ == Job::Browse) ok = hasBrowse() && navigation_.current().id == jobRouteId_;
    if (ok) {
        commitPrefetch(promoted);
    } else {
        if (!cancelled) {
            // Fail quietly while the reader is still away from the end; retry a bit later.
            prefetchRetryAt_ = static_cast<uint64_t>(sceKernelGetSystemTimeWide()) + 5000000;
            if (promoted) {
                navigation_.current().error = jobTypedError_;
                if (job_ == Job::Browse && hasBrowse()) browseState().error = jobTypedError_;
                status_ = jobError_.empty() ? (network_error[0] ? network_error : "载入失败，" BTN_TRIANGLE " 重试")
                                            : jobError_;
            }
        }
        job_ = Job::None;
    }
    prefetch_ = prefetchPromoted_ = false;
    transfer_cancel = 0;
    const Job next = queuedJob_;
    queuedJob_ = Job::None;
    if (pendingBack_) {
        pendingBack_ = false;
        back();
    } else if (next != Job::None) {
        startJob(next);
    }
}

void App::commitPrefetch(bool promoted) {
    const std::string status = status_;
    if (job_ != Job::Browse) jobPage_ = pfPage_;
    commitJob(true, promoted);
    if (!promoted) status_ = status;
    coverDirty_ = true;
}

bool App::loadPrevPage() {
    if (busy() || screen() != Screen::Home) return false;
    const Tab tab = root().tab;
    SlidingWindow* window = tab == Tab::Recommend ? &recommendWindow_
                          : tab == Tab::Hots      ? &hotsWindow_
                          : (tab == Tab::Search && root().searchView == SearchView::Results) ? &searchWindow_
                                                  : nullptr;
    if (!window) return false;
    const PageCursor* prev = window->prevRequest();
    if (!prev) return false;
    jobPage_ = prev->page;
    jobDirection_ = PageDirection::Backward;
    if (tab == Tab::Search) {
        if (root().query.empty()) return false;
        root().searchError.clear();
        jobSearchGeneration_ = searchGeneration_;
        jobQuery_ = root().query;
        startJob(Job::Search);
    } else {
        startJob(tab == Tab::Hots ? Job::Hots : Job::Recommend);
    }
    return true;
}

void App::loadNextPage() {
    if (busy() || !hasMore()) return;
    // The reader reached the end while the prefetch is still in flight: wait for it.
    const Job want = root().tab == Tab::Search ? Job::Search
                     : root().tab == Tab::Hots ? Job::Hots : Job::Recommend;
    if (prefetch_ && !prefetchPromoted_ && job_ == want &&
        (want != Job::Search || pfGeneration_ == searchGeneration_)) {
        prefetchPromoted_ = true;
        status_ = std::string(jobLabel(static_cast<int>(want))) + "…";
        return;
    }
    if (root().tab == Tab::Search) {
        if (root().query.empty()) return;
        startSearch();
    } else if (root().tab == Tab::Hots) {
        startHots();
    } else if (root().tab == Tab::Recommend) {
        startRecommend();
    }
}

void App::startDetail(const VideoCard& card) {
    jobCard_ = card;
    auto &page = navigation_.push<DetailRoute>();
    page.detail.card = card;
    startJob(Job::Detail);
}

void App::startComments() {
    startJob(Job::Comments);
}

void App::startPlay(const VideoCard& card) {
    jobCard_ = card;
    startJob(Job::Play);
}

void App::updateCoverQueue() {
    if (busy_ && !coverActive_) return;
    const size_t selected = hasBrowse()
                                ? browseState().selection : root().selection;
    const bool posters = hasBrowse() &&
                         isPgcPosterPage(browseState().page.request.kind);
    const bool videoGrid = hasBrowse() && preferences_.homeStyle == HomeStyle::Tiles &&
                           isVideoListPage(browseState().page);
    const size_t cols = (screen() == Screen::Home && root().tab != Tab::Search) ? homeColumns() : kGridColumns;
    const bool grid = (screen() == Screen::Home && root().tab != Tab::Search && !preferences_.metro()) || videoGrid;
    // Include the preceding row while the selected row scrolls into view.
    const size_t first = posters ? selected / 4 * 4
                       : grid    ? (selected >= cols ? (selected / cols - 1) * cols : 0)
                                 : (selected > 2 ? selected - 2 : 0);
    const size_t coverLimit = (screen() == Screen::Home && cols >= 3) ? 9 : kPageSize;
    if (!coverDirty_ && coverScreen_ == screen() && coverTab_ == root().tab &&
        coverPage_ == first && coverDepth_ == navigation_.size() &&
        coverSearchView_ == root().searchView &&
        coverSearchType_ == root().searchType &&
        coverEnabled_ == preferences_.showCovers) return;
    coverDirty_ = false;
    coverScreen_ = screen();
    coverTab_ = root().tab;
    coverPage_ = first;
    coverDepth_ = navigation_.size();
    coverSearchView_ = root().searchView;
    coverSearchType_ = root().searchType;
    coverEnabled_ = preferences_.showCovers;
    coverQueue_.clear();
    if (coverActive_) {
        WLOG_D(WLC_NET, "cover cancel key=%s reason=queue_rebuilt first=%zu", jobCover_.key.c_str(), first);
        transfer_cancel = 1;
    }
    if (!preferences_.showCovers || playbackReady_ || queuedJob_ != Job::None || pgcFilterOpen()) return;
    auto enqueue = [&](const std::string &key, std::string url) {
        if (key.empty() || url.empty() || url.size() > 4096 || coverQueue_.size() >= coverLimit) return;
        if (std::any_of(coverQueue_.begin(), coverQueue_.end(), [&](const CoverRequest &c) {
                return c.key == key;
            })) return;
        coverQueue_.push_back({key, std::move(url)});
    };
    if (screen() == Screen::Detail) {
        enqueue(detailState().detail.card.bvid, normalizePicture(detailState().detail.card.picture, true));
        for (size_t i = 0; i < detailState().detail.related.size() && i < 5; ++i)
            enqueue(detailState().detail.related[i].bvid,
                    normalizePicture(detailState().detail.related[i].picture, true));
    } else if (screen() == Screen::Home && root().tab != Tab::Mine &&
               (root().tab != Tab::Search || root().searchView == SearchView::Results)) {
        const auto &list = cards();
        for (size_t i = first; i < list.size() && i < first + coverLimit; ++i)
            enqueue(list[i].bvid, normalizePicture(list[i].picture, true));
    } else if (screen() == Screen::Mine) {
        const size_t total = history_.size() + later_.size();
        for (size_t i = first; i < total && i < first + (preferences_.metro() ? kPageSize : 2); ++i) {
            const auto &card = i < history_.size() ? history_[i] : later_[i - history_.size()];
            enqueue(card.bvid, normalizePicture(card.picture, true));
        }
    } else if (hasBrowse()) {
        if (browseState().page.request.kind == BrowseKind::Image) {
            const auto &page = browseState().page;
            const auto &ctx = browseState().context;
            if (!page.description.empty() && !ctx.picture.empty()) {
                auto url = normalizePicture(ctx.picture, false);
                const auto suffix = url.find('@');
                if (suffix != std::string::npos) url.resize(suffix);
                url += "@480w_480h.jpg";
                enqueue(page.description, std::move(url));
            }
            return;
        }
        const auto &items = browseState().page.items;
        for (size_t i = first; i < items.size() && i < first + (posters ? 4 : kPageSize); ++i) {
            const auto &item = items[i];
            if (item.picture.empty()) continue;
            if (!item.bvid.empty()) {
                // Video cards and video dynamics share the home feed's cover files.
                enqueue(item.bvid, normalizePicture(item.picture, true));
                continue;
            }
            const std::string key = pgcCoverKey(item);
            if (key.empty()) continue;
            auto url = normalizePicture(item.picture, false);
            const auto suffix = url.find('@');
            if (suffix != std::string::npos) url.resize(suffix);
            url += item.next.kind == BrowseKind::Season ? "@204w_272h_1c.jpg" : "@196w_110h_1c.jpg";
            enqueue(key, std::move(url));
        }
    }
}

void App::startCover() {
    if (coverActive_ || workerStarted_ || !preferences_.showCovers || playbackReady_ ||
        !network_ready() || queuedJob_ != Job::None || ui_is_animating()) return;
    while (!coverQueue_.empty()) {
        jobCover_ = std::move(coverQueue_.front());
        coverQueue_.erase(coverQueue_.begin());
        if (coverCacheHas(jobCover_.key)) continue;
        coverSucceeded_ = false;
        jobFinished_ = false;
        transfer_cancel = 0;
        workerApp = this;
        worker_ = sceKernelCreateThread("wilimini_cover", workerEntry, 0x24, 224 * 1024,
                                        PSP_THREAD_ATTR_USER, nullptr);
        if (worker_ < 0) return;
        coverActive_ = true;
        workerStarted_ = true;
        if (sceKernelStartThread(worker_, 0, nullptr) < 0) {
            sceKernelDeleteThread(worker_);
            worker_ = -1;
            coverActive_ = workerStarted_ = false;
        }
        return;
    }
}

void App::startJob(Job job) {
    if (busy_) {
        if (backgroundJob()) {
            queuedJob_ = job;
            transfer_cancel = 1;
            status_ = std::string(jobLabel(static_cast<int>(job))) + "…";
        }
        return;
    }
    coverQueue_.clear();
    coverDirty_ = true;
    if (coverActive_) {
        // Keep curl and the shared resolver on one worker. Foreground work
        // starts only after the cancelled cover has closed its file/socket.
        queuedJob_ = job;
        transfer_cancel = 1;
        network_progress_reset();
        busy_ = true;
        status_ = std::string(jobLabel(static_cast<int>(job))) + "…";
        return;
    }
    navigation_.current().playbackFailed = false;
    job_ = job;
    jobRouteId_ = navigation_.current().id;
    jobResult_ = -1;
    jobError_.clear();
    jobTypedError_ = {};
    navigation_.current().error = {};
    jobFinished_ = false;
    transfer_cancel = 0;
    network_progress_reset();
    network_error[0] = 0;
    stagedCards_.clear();
    stagedSearchTopics_.clear();
    stagedComments_.clear();
    stagedCommentNext_ = 0;
    stagedCommentsEnd_ = true;
    stagedHasMore_ = false;
    stagedDetail_ = VideoDetailView{};
    stagedPlayback_ = BiliPlayback{};
    busy_ = true;
    if (job != Job::HistoryReport && !prefetch_)
        status_ = std::string(jobLabel(static_cast<int>(job))) + "…";
    workerApp = this;
    worker_ = sceKernelCreateThread("wiliwili_job", workerEntry, 0x22, 224 * 1024, PSP_THREAD_ATTR_USER, nullptr);
    if (worker_ < 0) {
        busy_ = false;
        jobResult_ = -1;
        jobError_ = "无法启动网络线程";
        status_ = jobError_;
        return;
    }
    workerStarted_ = true;
    if (sceKernelStartThread(worker_, 0, nullptr) < 0) {
        sceKernelDeleteThread(worker_);
        worker_ = -1;
        workerStarted_ = false;
        busy_ = false;
        jobError_ = "无法启动网络线程";
        status_ = jobError_;
    }
}

void App::poll() {
    if (tileLaunching() && tileLaunchMs() >= kTileLaunchMs) tileFinishLaunch();
    updateCoverQueue();
    if (coverActive_) {
        if (!jobFinished_) return;
        joinJob();
        coverActive_ = false;
        // Invalidate only this cache key, even if navigation changed while the
        // completed file was being published. No card or page state is changed.
        if (coverSucceeded_ && !stagedCoverBytes_.empty()) {
            coverCachePut(jobCover_.key, std::move(stagedCoverBytes_));
            completedCoverKey_ = jobCover_.key;
            ++coverGeneration_;
        }
        stagedCoverBytes_.clear();
        transfer_cancel = 0;
        if (queuedJob_ != Job::None) {
            const Job next = queuedJob_;
            queuedJob_ = Job::None;
            busy_ = false;
            startJob(next);
            return;
        }
    }
    if (!busy_) {
        if (sessionCheckPending_) {
            sessionCheckPending_ = false;
            startJob(Job::AuthCheck);
        } else if (screen() == Screen::Login && !authError_ &&
                   (authView_.state == AuthState::WaitingScan ||
                    authView_.state == AuthState::WaitingConfirm) &&
                   static_cast<uint64_t>(sceKernelGetSystemTimeWide()) >= authPollAt_) {
            jobAuthKey_ = authView_.key;
            startJob(Job::AuthPoll);
        } else if (!playbackReady_ && !startPrefetchIfWanted()) startCover();
        return;
    }
    if (!jobFinished_)
        return;
    joinJob();
    busy_ = false;
    if (prefetch_) {
        finishPrefetch();
        return;
    }
    if (job_ == Job::HistoryReport) {
        if (jobResult_ != 0 && !transfer_cancel && jobTypedError_)
            logError("last-error.txt", jobTypedError_);
        job_ = Job::None;
        transfer_cancel = 0;
        const Job next = queuedJob_;
        queuedJob_ = Job::None;
        if (pendingBack_) {
            pendingBack_ = false;
            back();
        } else if (next != Job::None) startJob(next);
        return;
    }
    if (jobResult_ == 0 && !transfer_cancel && navigation_.contains(jobRouteId_)) {
        commitJob();
        coverDirty_ = true;
    } else {
        if (job_ == Job::Play || job_ == Job::CommunityPlay) {
            bili_finish_playback(&stagedPlayback_);
            stagedPlayback_ = BiliPlayback{};
            if (!transfer_cancel) {
                navigation_.current().playbackFailed = true;
                if (!jobTypedError_) jobTypedError_ = {ErrorDomain::Playback, ErrorKind::Unknown,
                    ErrorOperation::PreparePlayback, jobResult_, 0,
                    jobError_.empty() ? (network_error[0] ? network_error : "无法准备视频流") : jobError_};
            }
        }
        navigation_.current().error = jobTypedError_;
        if ((job_ == Job::Browse || job_ == Job::CommunityWrite || job_ == Job::CommunityPlay) && hasBrowse()) browseState().error = navigation_.current().error;
        status_ = transfer_cancel
                      ? "已取消"
                      : (navigation_.current().error ? errorMessage(navigation_.current().error)
                                : (jobError_.empty()
                                       ? (network_error[0] ? network_error : "载入失败，" BTN_TRIANGLE " 重试")
                                       : jobError_));
        if (navigation_.current().playbackFailed && !transfer_cancel) status_ += " · " BTN_TRIANGLE " 重试";
        if (navigation_.current().error)
            logError("last-error.txt", navigation_.current().error);
        if (job_ == Job::Search)
            root().searchError = transfer_cancel ? "" : status_;
        if (job_ == Job::AuthGenerate || job_ == Job::AuthPoll || job_ == Job::AuthCheck ||
            job_ == Job::AuthLogout) {
            authError_ = navigation_.current().error;
            if (transfer_cancel && !pendingBack_)
                authError_ = {ErrorDomain::Auth, ErrorKind::Cancelled, ErrorOperation::PollLogin};
        }
    }
    if (pendingBack_) {
        pendingBack_ = false;
        loginRefreshPending_ = false;
        transfer_cancel = 0;
        back();
        return;
    }
    if (loginRefreshPending_) {
        loginRefreshPending_ = false;
        transfer_cancel = 0;
        if (sessions_.current().valid()) {
            authView_ = {};
            authView_.state = AuthState::Restored;
            authView_.mid = sessions_.current().mid;
        }
        refreshLogin();
    }
    if (pendingAction_ != PendingAction::None) {
        const PendingAction action = pendingAction_;
        pendingAction_ = PendingAction::None;
        if (action == PendingAction::Comments) requestComments();
        else loadMoreComments();
    }
}

void App::joinJob() {
    if (workerStarted_ && worker_ >= 0) {
        sceKernelWaitThreadEnd(worker_, nullptr);
        sceKernelDeleteThread(worker_);
        worker_ = -1;
        workerStarted_ = false;
    }
}

size_t App::homeColumns() const {
    if (root().tab == Tab::Search)
        return preferences_.homeStyle == HomeStyle::Tiles ? kGridColumns : 1;
    if (preferences_.metro()) return 1;
    if (preferences_.shellLayout()) return 3;
    return kGridColumns;
}

const WindowSync& App::windowSync() const {
    static const WindowSync kEmpty{};
    if (screen() == Screen::Browse && hasBrowse()) return browseState().window.sync();
    if (screen() == Screen::Comments) return commentsState().window.sync();
    if (screen() == Screen::Home) {
        if (root().tab == Tab::Recommend) return recommendWindow_.sync();
        if (root().tab == Tab::Hots) return hotsWindow_.sync();
        if (root().tab == Tab::Search && root().searchView == SearchView::Results) return searchWindow_.sync();
    }
    return kEmpty;
}

void App::commitHomeFeed(std::vector<VideoCard>& feed, SlidingWindow& window,
                         int& nextPage, bool& hasMore, bool isPrefetch, bool promoted) {
    const PageDirection dir = isPrefetch ? PageDirection::Forward : jobDirection_;
    if (dir == PageDirection::Replace || window.activePages() == 0) {
        feed = std::move(stagedCards_);
        window.reset({jobPage_, {}, {}, 0, true},
                     {jobPage_ + 1, {}, {}, 0, stagedHasMore_},
                     feed.size());
        root().selection = 0;
        nextPage = jobPage_ + 1;
        hasMore = stagedHasMore_;
        return;
    }
    const size_t columns = homeColumns();
    if (dir == PageDirection::Backward) {
        std::vector<VideoCard> prepended;
        prepended.reserve(stagedCards_.size());
        for (auto& card : stagedCards_) {
            if (card.bvid.empty()) continue;
            const bool dupExisting = std::any_of(feed.begin(), feed.end(),
                [&card](const VideoCard& old) { return old.bvid == card.bvid; });
            const bool dupNew = std::any_of(prepended.begin(), prepended.end(),
                [&card](const VideoCard& old) { return old.bvid == card.bvid; });
            if (!dupExisting && !dupNew) prepended.push_back(std::move(card));
        }
        const size_t inserted = prepended.size();
        feed.insert(feed.begin(), std::make_move_iterator(prepended.begin()),
                    std::make_move_iterator(prepended.end()));
        const WindowTrim trim = window.pushFront(
            {jobPage_, {}, {}, 0, true},
            {jobPage_ + 1, {}, {}, 0, stagedHasMore_},
            inserted, columns, root().selection);
        if (trim.trimmed > 0 && trim.trimmed <= feed.size())
            feed.erase(feed.end() - static_cast<std::ptrdiff_t>(trim.trimmed), feed.end());
        root().selection = feed.empty() ? 0 : std::min(trim.selection, feed.size() - 1);
        if (const PageCursor* tail = window.tailEnd()) {
            nextPage = tail->page;
            hasMore = tail->hasMore;
        }
        return;
    }
    const size_t oldSize = feed.size();
    const size_t appended = appendUniqueCards(feed, stagedCards_);
    const size_t anchorSelection = (isPrefetch && !promoted) ? root().selection : oldSize;
    const WindowTrim trim = window.pushBack(
        {jobPage_, {}, {}, 0, true},
        {jobPage_ + 1, {}, {}, 0, stagedHasMore_},
        appended, anchorSelection, columns);
    if (trim.trimmed > 0 && trim.trimmed <= feed.size())
        feed.erase(feed.begin(), feed.begin() + static_cast<std::ptrdiff_t>(trim.trimmed));
    root().selection = feed.empty() ? 0 : std::min(trim.selection, feed.size() - 1);
    if (const PageCursor* tail = window.tailEnd()) {
        nextPage = tail->page;
        hasMore = tail->hasMore;
    }
}

void App::commitBrowseJob(PageDirection dir, bool isPrefetch, bool promoted) {
    if (!hasBrowse()) return;
    auto& frame = browseState();
    const PageCursor reqCursor = isPrefetch ? pfBrowseCursor_ : jobBrowseCursor_;
    const bool usesAuxCursor = frame.page.request.kind == BrowseKind::Notifications ||
                               frame.page.request.kind == BrowseKind::History;
    if (dir == PageDirection::Replace || frame.page.request.kind == BrowseKind::Season ||
        frame.window.activePages() == 0) {
        const bool openingSeason = frame.page.items.empty() && stagedBrowse_.request.kind == BrowseKind::Season;
        const int landing = seasonLanding_;
        seasonLanding_ = 0;
        std::vector<BrowseItem> preservedUpList;
        if (frame.page.request.kind == BrowseKind::DynamicFeed &&
            stagedBrowse_.request.kind == BrowseKind::DynamicFeed &&
            stagedBrowse_.upList.empty()) {
            preservedUpList = std::move(frame.page.upList);
        }
        frame.page = std::move(stagedBrowse_);
        if (!preservedUpList.empty()) frame.page.upList = std::move(preservedUpList);
#if BILI_EXTENDED_FEATURES
        const bool hasPgcModules =
            (frame.page.request.kind == BrowseKind::Bangumi ||
             frame.page.request.kind == BrowseKind::Cinema) &&
            !frame.page.pgcModules.empty();
        if (hasPgcModules) {
            if (frame.pgcModule >= frame.page.pgcModules.size()) frame.pgcModule = 0;
            frame.pgcModuleSelections.assign(frame.page.pgcModules.size(), 0);
            syncPgcModuleView(frame);
        }
        if (frame.page.request.kind == BrowseKind::PgcIndex) {
            frame.pgcPopOnFilterCancel = false;
        }
#endif
        if (frame.page.request.kind != BrowseKind::Season) {
            size_t windowCount = frame.page.items.size();
#if BILI_EXTENDED_FEATURES
            if (hasPgcModules) {
                for (const auto& mod : frame.page.pgcModules) {
                    if (mod.style == "double_feed") {
                        windowCount = mod.items.size();
                        break;
                    }
                }
            }
            const bool resetHasMore = hasPgcModules ? frame.page.pgcHasMore : frame.page.hasMore;
#else
            const bool resetHasMore = frame.page.hasMore;
#endif
            PageCursor endCursor{
                frame.page.request.page + 1,
                frame.page.nextCursor,
                usesAuxCursor ? frame.page.nextAux : frame.page.request.aux,
                0,
                resetHasMore};
            frame.window.reset(reqCursor, std::move(endCursor), windowCount);
        } else {
            frame.window.clear();
        }
        frame.selection = frame.page.items.empty() ? 0 : std::min(frame.selection, frame.page.items.size() - 1);
        if (openingSeason || landing > 0) {
            for (size_t i = 0; i < frame.page.items.size(); ++i)
                if (frame.page.items[i].next.kind == BrowseKind::Episode) { frame.selection = i; break; }
        } else if (landing < 0) {
            for (size_t i = frame.page.items.size(); i > 0; --i)
                if (frame.page.items[i - 1].next.kind == BrowseKind::Episode) { frame.selection = i - 1; break; }
        }
        ++frame.contentVersion;
        return;
    }
#if BILI_EXTENDED_FEATURES
    const bool pgcModules =
        (frame.page.request.kind == BrowseKind::Bangumi ||
         frame.page.request.kind == BrowseKind::Cinema) &&
        frame.pgcModule < frame.page.pgcModules.size();
    const bool nextHasMore = pgcModules ? stagedBrowse_.pgcHasMore : stagedBrowse_.hasMore;
#else
    const bool nextHasMore = stagedBrowse_.hasMore;
#endif
    PageCursor endCursor{
        reqCursor.page + 1,
        stagedBrowse_.nextCursor,
        usesAuxCursor ? stagedBrowse_.nextAux : frame.page.request.aux,
        0,
        nextHasMore};
    if (dir == PageDirection::Backward) {
        const auto& sourceItems = [&]() -> const std::vector<BrowseItem>& {
#if BILI_EXTENDED_FEATURES
            if (pgcModules && frame.pgcModule < stagedBrowse_.pgcModules.size() &&
                !stagedBrowse_.pgcModules[frame.pgcModule].items.empty()) {
                return stagedBrowse_.pgcModules[frame.pgcModule].items;
            }
#endif
            return stagedBrowse_.items;
        }();
        std::vector<BrowseItem> prepended;
        prepended.reserve(sourceItems.size());
        for (const auto& item : sourceItems) {
            if (item.key.empty() ||
                (std::none_of(frame.page.items.begin(), frame.page.items.end(),
                              [&](const BrowseItem& old) { return old.key == item.key; }) &&
                 std::none_of(prepended.begin(), prepended.end(),
                              [&](const BrowseItem& old) { return old.key == item.key; }))) {
                prepended.push_back(item);
            }
        }
        const size_t inserted = prepended.size();
        frame.page.items.insert(frame.page.items.begin(), prepended.begin(), prepended.end());
#if BILI_EXTENDED_FEATURES
        if (pgcModules) {
            auto& modItems = frame.page.pgcModules[frame.pgcModule].items;
            modItems.insert(modItems.begin(), prepended.begin(), prepended.end());
        }
#endif
        const WindowTrim trim = frame.window.pushFront(
            reqCursor, std::move(endCursor), inserted, browseColumns(frame), frame.selection);
        if (trim.trimmed > 0 && trim.trimmed <= frame.page.items.size()) {
            frame.page.items.erase(frame.page.items.end() - static_cast<std::ptrdiff_t>(trim.trimmed),
                                   frame.page.items.end());
#if BILI_EXTENDED_FEATURES
            if (pgcModules && trim.trimmed <= frame.page.pgcModules[frame.pgcModule].items.size()) {
                auto& modItems = frame.page.pgcModules[frame.pgcModule].items;
                modItems.erase(modItems.end() - static_cast<std::ptrdiff_t>(trim.trimmed), modItems.end());
            }
#endif
        }
        frame.selection = frame.page.items.empty() ? 0 : std::min(trim.selection, frame.page.items.size() - 1);
        if (const PageCursor* tail = frame.window.tailEnd()) {
            frame.page.request.page = std::max(1, tail->page - 1);
            frame.page.nextCursor = tail->cursor;
            frame.page.nextAux = tail->aux;
            frame.page.hasMore = tail->hasMore;
#if BILI_EXTENDED_FEATURES
            if (pgcModules) {
                frame.page.pgcHasMore = tail->hasMore;
                frame.page.hasMore = frame.page.pgcModules[frame.pgcModule].style == "double_feed" && frame.page.pgcHasMore;
            }
#endif
        }
        frame.ui = {};
        ++frame.contentVersion;
        return;
    }
    std::vector<BrowseItem> incoming;
    incoming.reserve(stagedBrowse_.items.size());
    for (auto& item : stagedBrowse_.items) {
        if (item.key.empty() ||
            (std::none_of(frame.page.items.begin(), frame.page.items.end(),
                          [&](const BrowseItem& old) { return old.key == item.key; }) &&
             std::none_of(incoming.begin(), incoming.end(),
                          [&](const BrowseItem& old) { return old.key == item.key; }))) {
            incoming.push_back(std::move(item));
        }
    }
    const size_t appended = incoming.size();
    for (auto& item : incoming) {
#if BILI_EXTENDED_FEATURES
        if (pgcModules) frame.page.pgcModules[frame.pgcModule].items.push_back(item);
#endif
        frame.page.items.push_back(std::move(item));
    }
    const size_t anchorSelection = (isPrefetch && !promoted)
        ? frame.selection
        : (frame.page.items.empty() ? 0 : std::min(frame.selection, frame.page.items.size() - 1));
    const WindowTrim trim = frame.window.pushBack(
        reqCursor, std::move(endCursor), appended, anchorSelection, browseColumns(frame));
    if (trim.trimmed > 0 && trim.trimmed <= frame.page.items.size()) {
        frame.page.items.erase(frame.page.items.begin(),
                               frame.page.items.begin() + static_cast<std::ptrdiff_t>(trim.trimmed));
#if BILI_EXTENDED_FEATURES
        if (pgcModules && trim.trimmed <= frame.page.pgcModules[frame.pgcModule].items.size()) {
            auto& modItems = frame.page.pgcModules[frame.pgcModule].items;
            modItems.erase(modItems.begin(), modItems.begin() + static_cast<std::ptrdiff_t>(trim.trimmed));
        }
#endif
    }
    frame.selection = frame.page.items.empty() ? 0 : std::min(trim.selection, frame.page.items.size() - 1);
    frame.page.request.page = stagedBrowse_.request.page;
    frame.page.request.cursor = stagedBrowse_.request.cursor;
    frame.page.hasMore = stagedBrowse_.hasMore;
#if BILI_EXTENDED_FEATURES
    if (pgcModules) {
        frame.page.pgcHasMore = stagedBrowse_.pgcHasMore;
        frame.page.hasMore = frame.page.pgcModules[frame.pgcModule].style == "double_feed" && frame.page.pgcHasMore;
    }
#endif
    frame.page.nextCursor = stagedBrowse_.nextCursor;
    frame.page.nextAux = stagedBrowse_.nextAux;
    ++frame.contentVersion;
}

void App::commitJob(bool isPrefetch, bool promoted) {
#if BILI_EXTENDED_FEATURES
    if (job_ == Job::PgcCondition) {
        if (stagedPgcConditionOk_) {
            const std::string type = stagedPgcCondition_.indexType;
            pgcConditions_[type] = std::move(stagedPgcCondition_);
            stagedPgcConditionOk_ = false;
            if (hasBrowse()) {
                auto &frame = browseState();
                initPgcFilterTabSelections(frame, type);
            }
            status_ = "筛选项已就绪";
        }
        job_ = Job::None;
        return;
    }
#endif
    const PageDirection dir = isPrefetch ? PageDirection::Forward : jobDirection_;
    if (job_ == Job::Browse) {
#if BILI_EXTENDED_FEATURES
        if (stagedPgcConditionOk_) {
            const std::string type = stagedPgcCondition_.indexType;
            pgcConditions_[type] = std::move(stagedPgcCondition_);
            stagedPgcConditionOk_ = false;
        }
#endif
        if (hasBrowse()) {
            auto &frame = browseState();
            commitBrowseJob(dir, isPrefetch, promoted);
            frame.error = {};
            status_ = frame.page.items.empty() ? "暂无内容" : frame.page.title;
        }
    } else if (job_ == Job::CommunityWrite) {
        job_ = Job::None;
        commitCommunityWrite();
        return;
    } else if (job_ == Job::AuthGenerate || job_ == Job::AuthCheck || job_ == Job::AuthLogout) {
        const bool clearAccount = stagedAuth_.state == AuthState::SignedOut || stagedAuth_.state == AuthState::SessionExpired;
        if (clearAccount) {
            clearAccountPages();
        }
        authView_ = std::move(stagedAuth_);
        authError_ = {};
        authPollAt_ = sceKernelGetSystemTimeWide() + 2000000;
        status_ = authStateMessage(authView_.state, preferences_.confirmWithCircle);
        if (job_ == Job::AuthCheck && dismissLoginAfterCheck_ && authView_.state == AuthState::SignedIn && screen() == Screen::Login) {
            dismissLoginAfterCheck_ = false; job_ = Job::None; back(); return;
        }
    } else if (job_ == Job::AuthPoll) {
        const auto next = stagedAuth_.state;
        if (next == AuthState::SignedIn) {
            authView_ = std::move(stagedAuth_);
            sessionCheckPending_ = true;
            dismissLoginAfterCheck_ = true;
        } else
            authView_.state = next;
        authError_ = {};
        authPollAt_ = sceKernelGetSystemTimeWide() + 2000000;
        status_ = authStateMessage(authView_.state, preferences_.confirmWithCircle);
    } else if (job_ == Job::SearchTopics) {
        root().searchTopics = std::move(stagedSearchTopics_);
        status_ = root().searchTopics.empty() ? "暂无热搜 · " BTN_SQUARE " 输入关键词" : "热搜已更新";
    } else if (job_ == Job::Recommend) {
        commitHomeFeed(recommend_, recommendWindow_, recommendPage_, recommendHasMore_, isPrefetch, promoted);
        status_ = "推荐 · 第 " + std::to_string(jobPage_) + " 页 · " +
                  (recommendHasMore_ ? BTN_DOWN " 到底继续加载" : "已加载完");
    } else if (job_ == Job::Hots) {
        commitHomeFeed(hots_, hotsWindow_, hotsPage_, hotsHasMore_, isPrefetch, promoted);
        status_ = "热门 · 第 " + std::to_string(jobPage_) + " 页 · " +
                  (hotsHasMore_ ? BTN_DOWN " 到底继续加载" : "已加载完");
    } else if (job_ == Job::Search) {
        if (stagedSearchGeneration_ != searchGeneration_) {
            job_ = Job::None;
            return;
        }
        commitHomeFeed(search_, searchWindow_, searchPage_, searchHasMore_, isPrefetch, promoted);

        const std::string kindLabel = searchTypeLabel(root().searchType);
        status_ = search_.empty() ? "没有找到相关" + kindLabel :
                  "搜索" + kindLabel + "：" + root().query + " · 已载入 " + std::to_string(search_.size()) + " 条" +
                      (searchHasMore_ ? " · " BTN_DOWN " 继续" : "");
    } else if (job_ == Job::Detail) {
        detailState().detail = std::move(stagedDetail_);
        detailState().loaded = true;
        detailState().part = 0;
        detailState().relatedSelection = 0;
        detailState().relatedFocus = false;
        detailState().collectionCursor = -1;
        for (size_t i = 0; i < detailState().detail.pages.size(); ++i)
            if (detailState().detail.pages[i].cid == detailState().detail.card.cid) detailState().part = i;
        const bool hasCol = !detailState().detail.collection.episodes.empty();
        status_ = "视频详情 · " + std::string(preferences_.confirmButton()) + " 播放" +
                  (hasCol ? " · " BTN_L " 合集" : "") + " · " BTN_R " 评论 · " BTN_SQUARE " 稍后观看";
        if (!detailState().autoPlayDone && !detailState().detail.card.bvid.empty() &&
            !navigation_.current().playbackFailed) {
            detailState().autoPlayDone = true;
            job_ = Job::None;
            requestPlayback(false, true);
            return;
        }
    } else if (job_ == Job::Comments) {
        auto& state = commentsState();
        if (dir == PageDirection::Replace || state.window.activePages() == 0) {
            state.items = std::move(stagedComments_);
            state.window.reset({1, {}, {}, jobCommentNext_, true},
                               {2, {}, {}, stagedCommentNext_, !stagedCommentsEnd_},
                               state.items.size());
            state.selected = 0;
            state.scroll = 0;
            state.next = stagedCommentNext_;
            state.end = stagedCommentsEnd_;
        } else if (dir == PageDirection::Backward) {
            const size_t inserted = stagedComments_.size();
            state.items.insert(state.items.begin(),
                               std::make_move_iterator(stagedComments_.begin()),
                               std::make_move_iterator(stagedComments_.end()));
            const WindowTrim trim = state.window.pushFront(
                {1, {}, {}, jobCommentNext_, true},
                {2, {}, {}, stagedCommentNext_, !stagedCommentsEnd_},
                inserted, 1, state.selected);
            if (trim.trimmed > 0 && trim.trimmed <= state.items.size())
                state.items.erase(state.items.end() - static_cast<std::ptrdiff_t>(trim.trimmed),
                                  state.items.end());
            state.selected = state.items.empty() ? 0 : std::min(trim.selection, state.items.size() - 1);
            if (const PageCursor* tail = state.window.tailEnd()) {
                state.next = tail->next;
                state.end = !tail->hasMore;
            }
        } else {
            const size_t added = stagedComments_.size();
            state.items.insert(state.items.end(),
                               std::make_move_iterator(stagedComments_.begin()),
                               std::make_move_iterator(stagedComments_.end()));
            const WindowTrim trim = state.window.pushBack(
                {1, {}, {}, jobCommentNext_, true},
                {2, {}, {}, stagedCommentNext_, !stagedCommentsEnd_},
                added, state.selected);
            if (trim.trimmed > 0 && trim.trimmed <= state.items.size())
                state.items.erase(state.items.begin(),
                                  state.items.begin() + static_cast<std::ptrdiff_t>(trim.trimmed));
            state.selected = state.items.empty() ? 0 : std::min(trim.selection, state.items.size() - 1);
            state.next = stagedCommentNext_;
            state.end = stagedCommentsEnd_;
        }
        state.ui = {};
        ++state.contentVersion;
        status_ = state.items.empty() ? "暂无评论" :
                  "评论 · " + std::to_string(state.items.size()) + " 条" +
                      (state.end ? " · 已加载完" : "");
    } else if (job_ == Job::Play || job_ == Job::CommunityPlay) {
        if (job_ == Job::Play) {
            playbackCard_ = jobCard_;
            playbackEpisode_ = playbackSeason_ = 0;
        } else {
            playbackInDetail_ = false;
            playbackAllowMiniReturn_ = false;
            playbackCard_ = {};
            playbackCard_.bvid = jobMedia_.bvid;
            playbackCard_.aid = jobMedia_.aid;
            playbackCard_.cid = jobMedia_.cid;
            playbackCard_.title = jobMedia_.title;
            playbackCard_.duration = jobMedia_.duration;
            playbackCard_.startMs = jobMedia_.startMs;
            playbackEpisode_ = jobMedia_.epId;
            playbackSeason_ = jobMedia_.seasonId;
        }
        if (playbackOverlayCid_ != playbackCard_.cid) {
            playerSettings_.subtitle_track = 0;
            playerSettings_.speed_pct = 100;
        }
        playbackOverlayCid_ = playbackCard_.cid;
        playback_ = stagedPlayback_;
        stagedPlayback_ = BiliPlayback{};
        playbackReady_ = true;
        status_ = playback_.streaming ? "在线缓冲 · 正在启动播放器" : "正在启动解码器";
    }
    job_ = Job::None;
}

void App::runJob() {
    if (job_ == Job::CommunityPlay) {
        if (jobMedia_.next.kind == BrowseKind::LiveStream) {
            jobResult_ = bili_prepare_live_playback(jobMedia_.text.c_str(), &stagedPlayback_);
        } else {
            BiliVideo video{};
            std::snprintf(video.bvid, sizeof(video.bvid), "%s", jobMedia_.bvid.c_str());
            std::snprintf(video.title, sizeof(video.title), "%s", jobMedia_.title.c_str());
            video.cid = static_cast<long long>(jobMedia_.cid); video.duration = jobMedia_.duration;
            jobResult_ = prepareEpisodePlayback(video,jobMedia_.epId,stagedPlayback_,jobError_,playbackQuality_, &jobTypedError_);
        }
#if BILI_EXTENDED_FEATURES
    } else if (job_ == Job::PgcCondition) {
        stagedPgcConditionOk_ = false;
        auto result = communityService_.loadPgcCondition(jobPgcConditionType_);
        if (!result) {
            jobTypedError_ = result.error;
            jobResult_ = -1;
        } else {
            stagedPgcCondition_ = std::move(result.value);
            stagedPgcConditionOk_ = true;
            jobResult_ = transfer_cancel ? -1 : 0;
        }
#endif
    } else if (job_ == Job::Browse) {
        const BrowseRequest &request = prefetch_ ? pfBrowse_ : jobBrowse_;
#if BILI_EXTENDED_FEATURES
        stagedPgcConditionOk_ = false;
        if (!prefetch_ && request.kind == BrowseKind::PgcIndex && !jobPgcConditionType_.empty()) {
            auto cond = communityService_.loadPgcCondition(jobPgcConditionType_);
            if (cond && !transfer_cancel) {
                stagedPgcCondition_ = std::move(cond.value);
                stagedPgcConditionOk_ = true;
            }
        }
#endif
        if (transfer_cancel) {
            jobResult_ = -1;
            return;
        }
        auto result = communityService_.load(request, sessions_.current());
        if (!result) { jobTypedError_ = result.error; jobResult_ = -1; }
        else {
            stagedBrowse_ = std::move(result.value);
            if (request.kind == BrowseKind::Conversation &&
                !stagedBrowse_.nextCursor.empty() &&
                stagedBrowse_.nextCursor != request.cursor) {
                CommunityWrite ack;
                ack.action = CommunityAction::Acknowledge;
                ack.id = request.id;
                ack.type = request.aux.empty() ? 1 : std::stoi(request.aux);
                ack.text = stagedBrowse_.nextCursor;
                // Wiliwili acknowledges the returned max_seqno without blocking
                // display on the acknowledgment response.
                communityService_.write(ack, sessions_.current());
            }
            for(const auto &item:stagedBrowse_.items) {
                if(transfer_cancel)break;
                if(item.next.kind==BrowseKind::Image && !item.picture.empty()) {
                    std::string url=normalizePicture(item.picture,false);
                    const auto suffix=url.find('@'); if(suffix!=std::string::npos)url.resize(suffix);
                    url+="@480w_480h.jpg";
                    unsigned char *raw=nullptr;
                    size_t rawBytes=0;
                    if(bili_http_download_memory(url.c_str(),&raw,&rawBytes,320*1024)==0 && raw) {
                        std::vector<uint8_t> payload(raw,raw+rawBytes);
                        bili_http_free(raw);
                        coverCachePut("community_image_"+item.next.id,std::move(payload));
                    } else {
                        bili_http_free(raw);
                    }
                }
            }
            jobResult_ = 0;
        }
    } else if (job_ == Job::CommunityWrite || job_ == Job::HistoryReport) {
        auto result = communityService_.write(
            job_ == Job::HistoryReport ? jobHistoryWrite_ : jobWrite_, sessions_.current());
        if (!result) { jobTypedError_ = result.error; jobResult_ = -1; }
        else { stagedWrite_ = std::move(result.value); jobResult_ = 0; }
    } else if (job_ == Job::AuthGenerate || job_ == Job::AuthPoll || job_ == Job::AuthCheck ||
        job_ == Job::AuthLogout) {
        Result<AuthView> result;
        if (job_ == Job::AuthGenerate)
            result = authService_.generate();
        else if (job_ == Job::AuthPoll)
            result = authService_.poll(jobAuthKey_);
        else if (job_ == Job::AuthCheck)
            result = authService_.check();
        else
            result = authService_.logout();
        if (!result) {
            jobTypedError_ = result.error;
            jobResult_ = -1;
        } else {
            stagedAuth_ = std::move(result.value);
            jobResult_ = 0;
        }
    } else if (job_ == Job::SearchTopics) {
        auto result = searchService_.topics();
        if (!result) {
            jobTypedError_ = result.error;
            jobResult_ = -1;
            return;
        }
        for (auto &topic : result.value) {
            topic.title = cleanTitle(topic.title);
            stagedSearchTopics_.push_back(std::move(topic));
        }
        jobResult_ = transfer_cancel ? -1 : 0;
    } else if (job_ == Job::Recommend) {
        const int page = prefetch_ ? pfPage_ : jobPage_;
        const int freshIdx = (recommendRefreshSeed_ - 1) * 4 + page;
        bool responded = false;
        bilibili::BilibiliClient::get_recommend(
            freshIdx, static_cast<int>(kRecommendPageSize), freshIdx == 1 ? 3 : 4, "V1", 3, 4,
            [&](bilibili::RecommendVideoListResultWrapper result) {
                for (const auto& item : result.item) {
                    VideoCard card = fromRecommend(item);
                    if (!card.bvid.empty()) stagedCards_.push_back(std::move(card));
                }
                // Non-video items (live/ad/bangumi) have empty bvid and are filtered out;
                // never treat a filtered page shorter than ps as end-of-feed.
                stagedHasMore_ = !result.item.empty();
                responded = true;
            },
            [&](const std::string& message, int code) {
                jobError_ = message + " (" + std::to_string(code) + ")";
            });
        if (!responded || (page == 1 && stagedCards_.empty())) {
            stagedCards_.clear();
            BiliHome fallback{};
            if (bili_home(page, &fallback) == 0) {
                for (int i = 0; i < fallback.count; ++i) {
                    VideoCard card;
                    card.bvid = fallback.videos[i].bvid;
                    card.cid = static_cast<uint64_t>(fallback.videos[i].cid);
                    card.title = fallback.videos[i].title;
                    card.author = fallback.videos[i].author;
                    card.picture = fallback.videos[i].picture;
                    card.duration = fallback.videos[i].duration;
                    card.views = static_cast<uint64_t>(fallback.videos[i].views);
                    stagedCards_.push_back(std::move(card));
                }
                stagedHasMore_ = fallback.count > 0;
                responded = !stagedCards_.empty();
                if (responded) jobError_.clear();
            }
        }
        if (!responded) {
            jobResult_ = -1;
            return;
        }
        jobResult_ = transfer_cancel ? -1 : 0;
    } else if (job_ == Job::Hots) {
        const int page = prefetch_ ? pfPage_ : jobPage_;
        bool responded = false;
        bilibili::BilibiliClient::get_hots_all(
            page, static_cast<int>(kHotsPageSize),
            [&](bilibili::HotsAllVideoListResult result, bool noMore) {
                for (const auto& item : result) {
                    VideoCard card = fromHots(item);
                    if (!card.bvid.empty()) stagedCards_.push_back(std::move(card));
                }
                stagedHasMore_ = !noMore && !result.empty();
                responded = true;
            },
            [&](const std::string& message, int code) {
                jobError_ = message + " (" + std::to_string(code) + ")";
            });
        if (!responded || (page == 1 && stagedCards_.empty())) {
            stagedCards_.clear();
            BiliHome fallback{};
            if (bili_home(page, &fallback) == 0) {
                for (int i = 0; i < fallback.count; ++i) {
                    VideoCard card;
                    card.bvid = fallback.videos[i].bvid;
                    card.cid = static_cast<uint64_t>(fallback.videos[i].cid);
                    card.title = fallback.videos[i].title;
                    card.author = fallback.videos[i].author;
                    card.picture = fallback.videos[i].picture;
                    card.duration = fallback.videos[i].duration;
                    card.views = static_cast<uint64_t>(fallback.videos[i].views);
                    stagedCards_.push_back(std::move(card));
                }
                stagedHasMore_ = fallback.count >= static_cast<int>(kPageSize);
                responded = !stagedCards_.empty();
                if (responded) jobError_.clear();
            }
        }
        if (!responded) {
            jobResult_ = -1;
            return;
        }
        jobResult_ = transfer_cancel ? -1 : 0;
    } else if (job_ == Job::Search) {
        const int page = prefetch_ ? pfPage_ : jobPage_;
        const std::string query = prefetch_ ? pfQuery_ : jobQuery_;
        const SearchType type = prefetch_ ? pfSearchType_ : jobSearchType_;
        const uint64_t generation = prefetch_ ? pfGeneration_ : jobSearchGeneration_;
        auto result = searchService_.search(
            {query, static_cast<unsigned>(page), generation, type});
        if (!result) {
            jobTypedError_ = result.error;
            jobResult_ = -1;
            return;
        }
        stagedSearchGeneration_ = result.value.request.generation;
        stagedHasMore_ = result.value.hasMore;
        for (const auto &video : result.value.videos)
            stagedCards_.push_back(fromSearch(video));
        jobResult_ = transfer_cancel ? -1 : 0;
    } else if (job_ == Job::Detail) {
        ApiParams params;
        if (jobCard_.bvid.size() > 2 && jobCard_.bvid.compare(0, 2, "av") == 0 &&
            jobCard_.bvid.find_first_not_of("0123456789", 2) == std::string::npos) {
            params.emplace_back("aid", jobCard_.bvid.substr(2));
        } else if (!jobCard_.bvid.empty()) {
            params.emplace_back("bvid", jobCard_.bvid);
        } else if (jobCard_.aid) {
            params.emplace_back("aid", std::to_string(jobCard_.aid));
        }
        AppError detailErr = BilibiliApi{}.getStream(
            bilibili::Api::DetailAll, params, false, ErrorOperation::Request,
            [&](const HttpResponse &resp, StreamApiMeta &meta) {
                parseVideoDetailStream(resp, stagedDetail_, meta);
            });
        if (detailErr && !transfer_cancel) {
            detailErr = BilibiliApi{}.getStream(
                bilibili::Api::Detail, params, false, ErrorOperation::Request,
                [&](const HttpResponse &resp, StreamApiMeta &meta) {
                    parseVideoDetailStream(resp, stagedDetail_, meta);
                });
        }
        if (detailErr) {
            jobTypedError_ = detailErr;
            jobError_ = errorMessage(detailErr);
            jobResult_ = -1;
            return;
        }
        if (stagedDetail_.card.bvid.empty()) stagedDetail_.card.bvid = jobCard_.bvid;
        if (!stagedDetail_.card.aid) stagedDetail_.card.aid = jobCard_.aid;
        if (stagedDetail_.card.mid.empty()) stagedDetail_.card.mid = jobCard_.mid;
        if (stagedDetail_.card.rcmdReason.empty()) stagedDetail_.card.rcmdReason = jobCard_.rcmdReason;
        stagedDetail_.card.cid = stagedDetail_.pages.empty() ? jobCard_.cid : stagedDetail_.pages[0].cid;
        stagedDetail_.card.title = cleanTitle(stagedDetail_.card.title.empty() ? jobCard_.title : stagedDetail_.card.title);
        if (stagedDetail_.card.author.empty()) stagedDetail_.card.author = jobCard_.author;
        stagedDetail_.card.picture = normalizePicture(
            stagedDetail_.card.picture.empty() ? jobCard_.picture : stagedDetail_.card.picture, true);
        if (!stagedDetail_.card.duration) stagedDetail_.card.duration = jobCard_.duration;
        for (auto &ep : stagedDetail_.collection.episodes) ep.title = cleanTitle(ep.title);
        for (auto &rel : stagedDetail_.related) {
            rel.title = cleanTitle(rel.title);
            rel.picture = normalizePicture(rel.picture, true);
            if (!rel.rcmdReason.empty()) rel.rcmdReason = cleanTitle(rel.rcmdReason);
        }
        if (stagedDetail_.pages.empty() && jobCard_.cid) {
            stagedDetail_.pages.push_back({jobCard_.cid, stagedDetail_.card.title, stagedDetail_.card.duration});
        }
        for (const auto &part : stagedDetail_.pages) {
            if (part.cid == jobCard_.cid) {
                stagedDetail_.card.cid = part.cid;
                stagedDetail_.card.startMs = jobCard_.startMs;
                break;
            }
        }
        if (sessions_.current().valid()) {
            auto progress = communityService_.videoProgress(stagedDetail_.card.bvid, stagedDetail_.card.cid);
            // Match Wiliwili: a different last_play_cid must not silently
            // switch the part the user opened.
            if (progress && progress.value.cid == stagedDetail_.card.cid)
                stagedDetail_.card.startMs = progress.value.positionMs;
        }
        jobResult_ = transfer_cancel ? -1 : 0;
    } else if (job_ == Job::Comments) {
        bool ok = false;
        bilibili::BilibiliClient::get_comment(
            std::to_string(detailState().detail.card.aid), jobCommentNext_, 3, 1,
            [&](bilibili::VideoCommentResultWrapper result) {
                auto append = [&](const bilibili::VideoCommentResult& reply, bool top) {
                    CommentItem item;
                    item.id = reply.rpid;
                    item.mid = reply.member.mid;
                    item.root = std::to_string(reply.root);
                    item.parent = std::to_string(reply.parent);
                    item.replies = static_cast<int>(reply.rcount);
                    item.action = static_cast<int>(reply.action);
                    item.author = reply.member.uname;
                    item.message = decodeEntities(reply.content.message);
                    item.time = reply.reply_control.time_desc;
                    if (item.time.empty() && reply.ctime) {
                        const std::time_t stamp = static_cast<std::time_t>(reply.ctime);
                        char buffer[32]{};
                        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", std::localtime(&stamp));
                        item.time = buffer;
                    }
                    for (const auto& nested : reply.replies) {
                        if (item.preview.size() >= 2) break;
                        ReplyPreview preview{nested.member.uname, trim(decodeEntities(nested.content.message))};
                        if (!preview.author.empty() && !preview.message.empty()) item.preview.push_back(std::move(preview));
                    }
                    item.like = static_cast<int>(reply.like);
                    item.top = top;
                    item.uploader = reply.member.is_uploader;
                    item.message = trim(item.message);
                    if (item.author.empty() || item.message.empty()) return;
                    const auto duplicate = [&item](const CommentItem& existing) {
                        if (item.id && existing.id) return item.id == existing.id;
                        return item.author == existing.author && item.message == existing.message &&
                               item.time == existing.time;
                    };
                    if (std::any_of(commentsState().items.begin(), commentsState().items.end(), duplicate) ||
                        std::any_of(stagedComments_.begin(), stagedComments_.end(), duplicate))
                        return;
                    stagedComments_.push_back(std::move(item));
                };
                if (jobCommentNext_ == 0)
                    for (const auto& reply : result.top_replies) append(reply, true);
                for (const auto& reply : result.replies) append(reply, false);
                stagedCommentNext_ = result.cursor.next;
                stagedCommentsEnd_ = result.cursor.is_end;
                if (stagedCommentNext_ <= 0 && !stagedCommentsEnd_) stagedCommentsEnd_ = true;
                ok = true;
            },
            [&](const std::string& message, int code) {
                jobError_ = message + " (" + std::to_string(code) + ")";
            });
        jobResult_ = ok && !transfer_cancel ? 0 : -1;
    } else if (job_ == Job::Play || job_ == Job::CommunityPlay) {
        BiliVideo video{};
        std::snprintf(video.bvid, sizeof(video.bvid), "%s", jobCard_.bvid.c_str());
        std::snprintf(video.title, sizeof(video.title), "%s", jobCard_.title.c_str());
        std::snprintf(video.author, sizeof(video.author), "%s", jobCard_.author.c_str());
        std::snprintf(video.picture, sizeof(video.picture), "%s", jobCard_.picture.c_str());
        video.cid = static_cast<long long>(jobCard_.cid);
        video.duration = jobCard_.duration;
        std::string playbackError;
        const int result = preparePlayback(video, stagedPlayback_, playbackError, playbackQuality_, &jobTypedError_);
        if (result < 0) {
            jobError_ = playbackError.empty() ? "无法准备视频流" : playbackError;
            jobResult_ = result;
            return;
        }
        jobResult_ = 0;
    }
    if (jobResult_ == 0 && !transfer_cancel) {
        const int bodySz = preferences_.bodySize;
        const bool compact = preferences_.shellLayout();
        if (job_ == Job::Recommend || job_ == Job::Hots || job_ == Job::Search) {
            prewarmCardGlyphs(stagedCards_, bodySz, compact && job_ != Job::Search);
        } else if (job_ == Job::Detail) {
            prewarmDetailGlyphs(stagedDetail_, bodySz, compact);
        } else if (job_ == Job::Browse) {
            prewarmBrowseGlyphs(stagedBrowse_, bodySz);
        } else if (job_ == Job::Comments) {
            prewarmCommentGlyphs(stagedComments_, bodySz);
        } else if (job_ == Job::SearchTopics) {
            bitmapPrewarmBegin();
            for (const auto& topic : stagedSearchTopics_) {
                bitmapPrewarmAdd(topic.title, bodySz);
                bitmapPrewarmAdd(topic.keyword, bodySz);
            }
            bitmapPrewarmCommit();
        }
    }
}

void App::seekPlayback(int64_t positionMs, bool paused, int quality) {
    if (quality) playbackQuality_ = quality;
    urlRefreshed_ = false;
    // Decoder and all source readers have joined. Cancelled range sources
    // cannot be reused; prepare fresh ones through the existing worker.
    bili_finish_playback(&playback_);
    playback_ = BiliPlayback{};
    playbackReady_ = false;
    playbackInDetail_ = false;
    playbackAllowMiniReturn_ = (screen() == Screen::Detail);
    playbackPaused_ = paused;
    playbackCard_.startMs = std::max<int64_t>(0, positionMs);
    if (playbackEpisode_) {
        jobMedia_.startMs = playbackCard_.startMs;
        startJob(Job::CommunityPlay);
    } else {
        startPlay(playbackCard_);
    }
}

void App::finishPlayback(int error, unsigned frames, int eof, int cancelled, PspVideoStage stage,
                         int64_t positionMs, bool allowUrlRefresh) {
    const int streamHttpStatus = bili_playback_http_status(&playback_);
    if (frames > 0) urlRefreshed_ = false;
    if (allowUrlRefresh && !cancelled && error < 0 && streamHttpStatus == 403 && !urlRefreshed_) {
        WLOG_W(WLC_CLIENT, "stream expired (HTTP 403) at %lld ms; refreshing playurl",
               static_cast<long long>(positionMs));
        seekPlayback(positionMs, false);
        urlRefreshed_ = true;
        return;
    }
    urlRefreshed_ = false;
    playbackPaused_ = false;
    playbackInDetail_ = false;
    playbackAllowMiniReturn_ = false;
    playbackOverlayCid_ = 0;
    const int cacheResult = bili_finish_playback(&playback_);
    playbackReady_ = false;
    playback_ = BiliPlayback{};
    if (cacheResult < 0 && error == 0 && !cancelled) {
        error = cacheResult;
        stage = PSP_VIDEO_STAGE_CLEANUP;
    }
    // FFmpeg can report AVERROR_INVALIDDATA (-1094995529) when a network stream
    // fails mid-box or mid-packet; surface the underlying stream I/O failure.
    if (!cancelled && error == -1094995529 && cacheResult < 0)
        error = -5;
    navigation_.current().playbackFailed = error < 0 && !cancelled;
    if (navigation_.current().playbackFailed) {
        navigation_.current().error = pspapp::playbackError(error, stage);
        if (streamHttpStatus > 0)
            navigation_.current().error.httpStatus = streamHttpStatus;
        status_ = errorMessage(navigation_.current().error);
        logError("last-error.txt", navigation_.current().error);
        if (FILE *out = std::fopen("last-playback-error.txt", "w")) {
            std::fprintf(out, "stage=%s\nerror=%d\ncleanup_error=%d\nframes=%u\nmessage=%s\n",
                         psp_video_stage_name(stage), error, cacheResult, frames, status_.c_str());
            std::fclose(out);
        }
    } else {
        status_ = std::string(cancelled ? "播放已取消" : "播放完成") + " · " + std::to_string(frames) + " 帧" +
                  (eof ? " · EOF" : "");
        if (eof && !cancelled && screen() == Screen::Detail) {
            const auto &col = detailState().detail.collection;
            if (col.currentIndex >= 0 && static_cast<size_t>(col.currentIndex + 1) < col.episodes.size()) {
                detailState().collectionCursor = col.currentIndex + 1;
                status_ += " · " BTN_L " 合集下一集";
            }
        }
    }
    if (frames && playbackCard_.aid && playbackCard_.cid) {
        playbackCard_.startMs = eof ? 0 : std::max<int64_t>(0, positionMs);
        rememberHistory(playbackCard_);
        for (auto &entry : navigation_.entries()) {
            if (auto *page = std::get_if<DetailRoute>(&entry.state)) {
                const uint64_t selectedCid = page->part < page->detail.pages.size()
                    ? page->detail.pages[page->part].cid : page->detail.card.cid;
                if (page->detail.card.aid == playbackCard_.aid && selectedCid == playbackCard_.cid) {
                    page->detail.card.cid = playbackCard_.cid;
                    page->detail.card.startMs = playbackCard_.startMs;
                }
            } else if (auto *page = std::get_if<BrowseRoute>(&entry.state)) {
                for (auto &item : page->page.items)
                    if (item.aid == playbackCard_.aid && item.cid == playbackCard_.cid)
                        item.startMs = playbackCard_.startMs;
            }
        }
        if (!navigation_.current().playbackFailed && sessions_.current().valid()) {
            jobHistoryWrite_ = {};
            jobHistoryWrite_.action = CommunityAction::ReportHistory;
            jobHistoryWrite_.aid = playbackCard_.aid;
            jobHistoryWrite_.cid = playbackCard_.cid;
            jobHistoryWrite_.progress = eof ? playbackCard_.duration : static_cast<int>(positionMs / 1000);
            jobHistoryWrite_.duration = playbackCard_.duration;
            jobHistoryWrite_.episodeId = playbackEpisode_;
            jobHistoryWrite_.seasonId = playbackSeason_;
            startJob(Job::HistoryReport);
        }
    }
    (void)error;
}

}  // namespace pspapp
