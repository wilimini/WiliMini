#pragma once

#include <cassert>
#include <cstdint>
#include <cstddef>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "services/community_service.hpp"
#include "services/search_service.hpp"
#include "sliding_window.hpp"

namespace pspapp {

enum class Tab { Recommend, Hots, Search, Mine, Discover };
enum class Screen { Home, Detail, Comments, Mine, Login, Settings, About, Licenses, LicenseText, Update, Browse, Music };
enum class FocusArea { Content, Navigation, Categories };
enum class SearchView { Landing, History, Results };

struct VideoCard {
    std::string bvid;
    std::string title;
    std::string author;
    std::string picture;
    std::string mid;
    std::string rcmdReason;
    uint64_t aid = 0;
    uint64_t cid = 0;
    uint64_t seasonId = 0;
    uint64_t views = 0;
    uint64_t danmaku = 0;
    int64_t pubdate = 0;
    int duration = 0;
    int64_t startMs = 0;
};

struct VideoPart {
    uint64_t cid = 0;
    std::string title;
    int duration = 0;
};

struct VideoCollectionEpisode {
    uint64_t aid = 0;
    uint64_t cid = 0;
    std::string bvid;
    std::string title;
    std::string section;
    int duration = 0;
};

struct VideoCollection {
    uint64_t id = 0;
    std::string title;
    size_t windowOffset = 0; // 0-based global index of episodes[0]
    int totalCount = 0;
    int currentIndex = -1;   // index into episodes (-1 if not present)
    std::vector<VideoCollectionEpisode> episodes;
};

struct VideoDetailView {
    VideoCard card;
    std::string description;
    std::vector<VideoPart> pages;
    VideoCollection collection;
    std::vector<VideoCard> related;
    uint64_t danmaku = 0;
    uint64_t like = 0;
    uint64_t coin = 0;
    uint64_t favorite = 0;
};

// Two reply previews shown under an expanded comment.
struct ReplyPreview {
    std::string author, message;
};

// Per-page state of a comment list (video comments or a reply thread).
struct CommentUi {
    bool expanded = false;  // the selected comment shows its whole text
    bool menuOpen = false;  // action card over the list
    int menuIndex = 0;
    int inner = 0;          // first visible message line while expanded
};

struct CommentItem {
    uint64_t id = 0;
    std::string author;
    std::string message;
    std::string time;
    int like = 0;
    bool top = false;
    bool uploader = false;
    std::string mid, root, parent;
    int replies = 0, action = 0;
    std::vector<ReplyPreview> preview;
};

// Only the root changes tabs. Every child is an independent page instance.
struct RootRoute {
    Tab tab = Tab::Recommend;
    size_t selection = 0, tabSelections[5]{};
    int navigationSelection = 0;
    SearchView searchView = SearchView::Landing;
    SearchType searchType = SearchType::Video;
    size_t searchLandingSelection = 0;
    std::string query, searchError;
    std::vector<SearchTopic> searchTopics;
};
struct DetailRoute {
    static constexpr Screen kind = Screen::Detail;
    VideoDetailView detail;
    size_t part = 0;
    size_t relatedSelection = 0;
    int collectionCursor = -1; // pre-selected episode when opening L collection (-1 = current)
    int action = 0;            // 0=全屏, 1=赞, 2=币, 3=收藏, 4=音乐 (Material detail layout)
    bool liked = false;
    int coins = 0;
    bool fav = false;
    int likeHoldPct = 0;       // 0..100 long-press triple-like charge progress
    int likePulsePct = 0;      // 100..0 completion burst animation progress
    int likePulseKind = 0;     // 1=single like, 2=triple like
    uint64_t likeHoldStartUs = 0;
    uint64_t likePulseUntilUs = 0;
    bool likeHolding = false;
    bool likeHoldConsumed = false;
    bool loaded = false;
    bool autoPlayDone = false;
    bool relatedFocus = false;
};
struct CommentsRoute {
    static constexpr Screen kind = Screen::Comments;
    std::vector<CommentItem> items;
    size_t selected = 0;
    int scroll = 0, scrollLimit = 0, next = 0;
    bool end = true;
    CommentUi ui;
    SlidingWindow window;
    uint32_t contentVersion = 0;
};
#if BILI_EXTENDED_FEATURES
// Per-page state of the PGC index filter sheet (mirrors wiliwili's IndexView).
struct PgcFilterUi {
    bool open = false;
    int tabIndex = 0;   // active category tab (0..5 into pgcIndexTypes())
    int rowIndex = 0;   // focused filter row in active category
    int rowScroll = 0;  // first visible filter row
    std::map<std::string, std::vector<size_t>> selections;
};
#endif

struct BrowseRoute {
    static constexpr Screen kind = Screen::Browse;
    BrowsePage page;
    BrowseItem context;
    size_t selection = 0;
    bool dynamicUpFocus = false;
    size_t dynamicUpSelection = 0;
#if BILI_EXTENDED_FEATURES
    size_t pgcModule = 0;
    std::vector<size_t> pgcModuleSelections;
    bool pgcPopOnFilterCancel = false;
    PgcFilterUi pgcFilter;
#endif
    int scroll = 0, scrollLimit = 0;
    AppError error;
    bool confirmingDelete = false;
    CommentUi ui;
    SlidingWindow window;
    uint32_t contentVersion = 0;
};
struct LoginRoute { static constexpr Screen kind = Screen::Login; };
struct SettingsRoute {
    static constexpr Screen kind = Screen::Settings;
    size_t selection = 0;
    size_t scroll = 0;
};
// Music mode: which panel fills the right half of the Now Playing screen.
enum class MusicPanel { Controls, Lyrics, Queue };
struct MusicRoute {
    static constexpr Screen kind = Screen::Music;
    MusicPanel panel = MusicPanel::Controls;
    size_t queueFocus = 0;
};
struct UpdateRoute { static constexpr Screen kind = Screen::Update; };
struct AboutRoute { static constexpr Screen kind = Screen::About; };
struct LicensesRoute {
    static constexpr Screen kind = Screen::Licenses;
    size_t selection = 0;
};
struct LicenseTextRoute {
    static constexpr Screen kind = Screen::LicenseText;
    std::string text;
    int scroll = 0, scrollLimit = 0;
};
using RouteState = std::variant<RootRoute, DetailRoute, CommentsRoute, BrowseRoute,
                                LoginRoute, SettingsRoute,
                                AboutRoute, LicensesRoute, LicenseTextRoute, UpdateRoute, MusicRoute>;
struct RouteEntry {
    uint64_t id;
    RouteState state;
    FocusArea focus = FocusArea::Content;
    AppError error;
    bool playbackFailed = false;
    Screen screen() const {
        return std::visit([](const auto &page) {
            if constexpr (std::is_same_v<std::decay_t<decltype(page)>, RootRoute>)
                return page.tab == Tab::Mine ? Screen::Mine : Screen::Home;
            else return page.kind;
        }, state);
    }
};

class NavigationStack {
public:
    NavigationStack() { push(RootRoute{}); }
    const RouteEntry &current() const { return entries_.back(); }
    RouteEntry &current() { return entries_.back(); }
    size_t size() const { return entries_.size(); }
    template<class T> T &push(T page = {}) {
        entries_.push_back({nextId_++, RouteState{std::move(page)}, FocusArea::Content, {}, false});
        return std::get<T>(entries_.back().state);
    }
    bool pop() {
        if (entries_.size() == 1) return false;
        entries_.pop_back();
        return true;
    }
    void clearChildren() { entries_.erase(entries_.begin() + 1, entries_.end()); }
    bool contains(uint64_t id) const {
        for (const auto &entry : entries_) if (entry.id == id) return true;
        return false;
    }
    // Lookup includes ancestors (e.g. the detail page below a comments page).
    // Do not retain references across push/pop/clearChildren.
    template<class T> T *find() {
        for (auto it = entries_.rbegin(); it != entries_.rend(); ++it)
            if (auto *page = std::get_if<T>(&it->state)) return page;
        return nullptr;
    }
    template<class T> const T *find() const {
        for (auto it = entries_.rbegin(); it != entries_.rend(); ++it)
            if (const auto *page = std::get_if<T>(&it->state)) return page;
        return nullptr;
    }
    template<class T> T &get() { auto *page = find<T>(); assert(page); return *page; }
    template<class T> const T &get() const { const auto *page = find<T>(); assert(page); return *page; }
    std::vector<RouteEntry> &entries() { return entries_; }
    const std::vector<RouteEntry> &entries() const { return entries_; }
private:
    std::vector<RouteEntry> entries_;
    uint64_t nextId_ = 1;
};

} // namespace pspapp
