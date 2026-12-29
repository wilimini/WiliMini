#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include <pspkernel.h>

#include "bilibili.h"
#include "music_session.hpp"
#include "navigation.hpp"
#include "preferences.hpp"
#include "tile_layout.hpp"
#include "services/auth_service.hpp"
#include "services/search_service.hpp"
#include "services/community_service.hpp"
#include "services/update_controller.hpp"
#include <memory>

namespace pspapp {

// Applies the saved log level and per-channel overrides to the process-wide logger.
void applyLogPreferences(const Preferences& preferences);
// Applies the saved PSP CPU/bus clock frequency immediately.
void applyCpuClockPreference(const Preferences& preferences);


struct LocalVideo {
    std::string bvid;
    std::string title;
    std::string author;
    std::string picture;
    uint64_t aid = 0;
    uint64_t cid = 0;
    int duration = 0;
    uint64_t playedAt = 0;
    int64_t positionMs = 0;
};

class App {
public:
    App();
    ~App();

    void init();
    void poll();
    void shutdown();

    void switchTab(int direction);
    void shoulder(int direction);
    bool atTabRoot() const;
    void setTab(Tab tab);
    Tab tab() const { return root().tab; }
    Screen screen() const { return navigation_.current().screen(); }
    FocusArea focusArea() const { return navigation_.current().focus; }
    int navigationSelection() const { return root().navigationSelection; }
    void openSettings();
    // Tile home screen. The hub is the root view while the tile theme is on and no tab has
    // been entered; child pages opened from it return to it when popped.
    bool tileHubVisible() const { return preferences_.tileHome() && hubOpen_ && navigation_.size() == 1; }
    int tileSelection() const { return hubSelection_; }
    // Changes whenever the visible page changes (route, tab or search view); drives page transitions.
    uint64_t pageKey() const {
        return navigation_.current().id * 64 + static_cast<uint64_t>(root().tab) * 8 +
               static_cast<uint64_t>(root().searchView);
    }
    void tileMove(int dx, int dy);
    void tileActivate();
    // Main screen = the root view (tile hub or a tab root). START opens the cloud content
    // page (我的 / 云端内容) there instead of exiting the client.
    bool atMainScreen() const {
        return navigation_.size() == 1 && (screen() == Screen::Home || screen() == Screen::Mine);
    }
    void openCloudContent();
    // Confirm starts a short launch animation; the destination opens when it ends (see poll()).
    bool tileLaunching() const { return hubLaunchAt_ != 0; }
    int tileLaunchMs() const;
    void tileFinishLaunch();
    bool tileLive(TileId tile, std::string& big, std::string& small) const;
    std::string tileSubtitle(TileId tile) const;
    void changeSetting(int direction = 1);
    bool utilityPage() const { return screen() >= Screen::Settings && screen() <= Screen::Update; }
    const Preferences& preferences() const { return preferences_; }
    // ME_BACKEND_* loaded by the bootstrap; -1 when native ME is not in use.
    int activeMeBackend() const { return activeMeBackend_; }
    void setActiveMeBackend(int backend) { activeMeBackend_ = backend; }
    size_t settingSelection() const { return navigation_.get<SettingsRoute>().selection; }
    size_t settingsScroll() const { return navigation_.get<SettingsRoute>().scroll; }
    size_t licenseSelection() const { return navigation_.get<LicensesRoute>().selection; }
    const std::string& licenseText() const { return navigation_.get<LicenseTextRoute>().text; }
    int documentScroll() const { return navigation_.get<LicenseTextRoute>().scroll; }
    void setDocumentScrollLimit(int limit) { navigation_.get<LicenseTextRoute>().scrollLimit = limit; }
    unsigned coverGeneration() const { return coverGeneration_; }
    const std::string &completedCoverKey() const { return completedCoverKey_; }
    std::string buildVersion() const;
    // Settings > Check for updates (issue #26). The controller runs on its own worker thread.
    UpdateSnapshot updateSnapshot() const { return update_ ? update_->snapshot() : UpdateSnapshot{}; }
    bool updateBusy() const { return update_ && update_->busy(); }
    void cancelUpdate() { if (update_) update_->cancel(); }
    const std::string& updateVersion() const { return updateVersion_; }
    std::string updateVersionNow() const { return buildVersion(); }
    const char* updateChannelName() const { return kUpdateSources[preferences_.updateChannel == 1 ? 1 : 0].name; }
    void changeUpdateChannel();
    // One-time message after start-up about the last update (see wili_update_swap.h):
    // shown as a modal that waits for a button; dismissing deletes the note.
    bool noticeVisible() const { return !noticeKind_.empty(); }
    bool noticeFailed() const { return noticeKind_ == "failed"; }
    const std::vector<std::string>& noticeLog() const { return noticeLog_; }
    void loadUpdateNotice();
    void dismissUpdateNotice();

    void openBrowse(BrowseRequest request);
    void browseMore();
    void browseRefresh();
    void browseActivate();
    void browseMove(int dx, int dy);
    void browseBack();
    void communityWrite(CommunityWrite request);
    void commentActions();
    void selectComment(int direction);
    void beginComment();
    // Comment lists: video comments and reply threads share one design and one set of controls.
    enum class CommentTile { Reply, Like, Replies, More };
    bool commentPage() const;
    int commentSelectedRow() const;
    bool commentExpanded() const;
    bool commentCanOpenReplies() const;
    int commentInner() const;
    void commentSetInner(int line);
    bool commentMenuOpen() const;
    int commentMenuIndex() const;
    std::vector<CommentTile> commentMenuTiles() const;
    void commentMoveSelection(int dy);
    void commentConfirm();
    void commentCollapse();
    void commentOpenMenu();
    void commentMenuMove(int dx);
    void commentMenuClose();
    void commentMenuActivate();
    void beginMessage();
    void submitCommunityInput(const std::string &text);
    bool communityInputPending() const { return communityInputPending_; }
    const std::string &communityDraft() const { return communityDraft_; }
    void cancelCommunityInput() { communityInputPending_ = false; }
    bool hasBrowse() const { return screen() == Screen::Browse; }
    const BrowsePage &browsePage() const { return browseState().page; }
    const AppError &browseError() const { return browseState().error; }
    size_t browseSelection() const { return browseState().selection; }
    bool dynamicUpFocus() const { return hasBrowse() && browseState().dynamicUpFocus; }
    size_t dynamicUpSelection() const { return hasBrowse() ? browseState().dynamicUpSelection : 0; }
    int browseScroll() const { return browseState().scroll; }
    size_t selectedComment() const { return commentsState().selected; }
    const WindowSync &windowSync() const;
    void setBrowseScrollLimit(int limit) { browseState().scrollLimit = limit; }
    void communityShortcut();
    void openVideoActions();
    void openVideoCollection();
#if BILI_EXTENDED_FEATURES
    size_t pgcModule() const { return hasBrowse() ? browseState().pgcModule : 0; }
    void pgcSwitchModule(int direction);
    bool pgcFilterOpen() const { return hasBrowse() && browseState().pgcFilter.open; }
    const PgcFilterUi &pgcFilterUi() const { return browseState().pgcFilter; }
    const PgcIndexCondition *pgcCondition(const std::string &indexType) const;
    std::vector<std::string> pgcActiveLabels() const;
    void pgcFilterOpenOverlay();
    void pgcFilterCloseOverlay();
    void pgcFilterSwitchTab(int direction);
    void pgcFilterMove(int dx, int dy);
    void pgcFilterReset();
    void pgcFilterApply();
#else
    static constexpr size_t pgcModule() { return 0; }
    static constexpr bool pgcFilterOpen() { return false; }
#endif

    void refresh();
    void cancelRequest();
    void moveSelection(int dx, int dy);
    void activate();
    void back();
    void search(const std::string &keyword);
    bool searchInputSelected() const;
    void removeSearchHistory();
    SearchView searchView() const { return root().searchView; }
    SearchType searchType() const { return root().searchType; }
    void switchSearchType(int direction);
    const std::vector<SearchTopic> &searchTopics() const { return root().searchTopics; }
    const std::string &searchError() const { return root().searchError; }
    void retry();
    void openLogin();
    void refreshLogin();
    void logout();
    const AuthView &auth() const { return authView_; }
    const AppError &authError() const { return authError_; }
    const AppError &error() const { return navigation_.current().error; }
    void setStatus(const std::string &status) { status_ = status; }
    void requestComments();
    void loadMoreComments();
    void loadPrevComments();
    uint32_t commentContentVersion() const;
    void scrollComments(int amount);
    void setCommentScrollLimit(int limit) { commentsState().scrollLimit = limit; }
    void toggleLater();
    void requestPlayback(bool fromStart = false, bool inDetail = false);
    void openRelatedVideo(size_t index);
    bool playbackInDetail() const { return playbackInDetail_; }
    bool playbackAllowMiniReturn() const { return playbackAllowMiniReturn_; }
    bool detailRelatedFocus() const { return detailState().relatedFocus; }
    size_t detailRelatedSelection() const { return detailState().relatedSelection; }
    int detailAction() const { return screen() == Screen::Detail ? detailState().action : 0; }
    bool detailLiked() const { return screen() == Screen::Detail && detailState().liked; }
    int detailCoins() const { return screen() == Screen::Detail ? detailState().coins : 0; }
    bool detailFav() const { return screen() == Screen::Detail && detailState().fav; }
    int detailLikeHoldPct() const { return screen() == Screen::Detail ? detailState().likeHoldPct : 0; }
    int detailLikePulsePct() const { return screen() == Screen::Detail ? detailState().likePulsePct : 0; }
    int detailLikePulseKind() const { return screen() == Screen::Detail ? detailState().likePulseKind : 0; }
    void updateDetailLikeHold(bool confirmHeld, uint64_t nowUs);
    void toggleDetailLike(uint64_t nowUs);
    void triggerDetailTriple(uint64_t nowUs);
    std::string authCsrf() const;
    size_t homeGridColumns() const { return homeColumns(); }
    // Music mode: audio only, the parts of the open video as a queue. Starts from the detail page.
    enum class MusicKey { Confirm, Previous, Next, SeekBack, SeekForward, Up, Down, Repeat, Queue, Lyrics };
    void startMusic();
    void musicKey(MusicKey key);
    bool musicActive() const { return music_ != nullptr; }
    MusicView musicView() const { return music_ ? music_->view(true) : MusicView{}; }
    const std::vector<MusicTrack>& musicTracks() const;
    MusicPanel musicPanel() const { return navigation_.get<MusicRoute>().panel; }
    size_t musicQueueFocus() const { return navigation_.get<MusicRoute>().queueFocus; }
    bool detailReady() const { return detailState().loaded; }
    int64_t detailStartMs() const { return selectedDetailCard().startMs; }
    void finishPlayback(int error, unsigned frames, int eof, int cancelled,
                        PspVideoStage stage = PSP_VIDEO_STAGE_NONE, int64_t positionMs = 0,
                        bool allowUrlRefresh = false);
    void seekPlayback(int64_t positionMs, bool paused, int quality = 0);
    const VideoCard& playbackCard() const { return playbackCard_; }
    PspVideoSettings playerSettings() const { return playerSettings_; }
    void setPlayerSettings(const PspVideoSettings& settings) { playerSettings_ = settings; }
    const std::string& playbackTitle() const { return playbackCard_.title; }
    bool playbackPaused() const { return playbackPaused_; }
    int64_t playbackStartMs() const { return playbackCard_.startMs; }
    bool playbackFailed() const { return navigation_.current().playbackFailed; }

    bool busy() const { return busy_ && (!backgroundJob() || pendingBack_); }
    bool pollingLogin() const { return busy_ && job_ == Job::AuthPoll; }
    bool playbackReady() const { return playbackReady_; }
    BiliPlayback &playback() { return playback_; }
    const BiliPlayback &playback() const { return playback_; }
    const VideoDetailView &detail() const { return detailState().detail; }
    const VideoDetailView *parentDetail() const;
    const std::vector<VideoCard> &cards() const;
    const std::vector<CommentItem> &comments() const { return commentsState().items; }
    const std::vector<LocalVideo> &history() const { return history_; }
    const std::vector<LocalVideo> &later() const { return later_; }
    const std::vector<std::string> &searchHistory() const { return searchHistory_; }
    const std::string &status() const { return status_; }
    const std::string &query() const { return root().query; }
    size_t selection() const { return root().selection; }
    size_t detailPart() const { return detailState().part; }
    int commentScroll() const { return commentsState().scroll; }
    bool commentsEnd() const { return commentsState().end; }
    int page() const;
    bool hasMore() const;
    bool currentIsLater() const;

private:
    enum class Job {
        None,
        Recommend,
        Hots,
        Search,
        Detail,
        Comments,
        Play,
        SearchTopics,
        AuthGenerate,
        AuthPoll,
        AuthCheck,
        AuthLogout,
        Browse,
        PgcCondition,
        CommunityWrite,
        CommunityPlay,
        HistoryReport
    };

    // Jobs that never block input. A new foreground job cancels them and takes over.
    bool backgroundJob() const {
        return ((job_ == Job::HistoryReport) || (prefetch_ && !prefetchPromoted_)) &&
               queuedJob_ == Job::None && !coverActive_;
    }
    // Next-page prefetch for video lists: runs between cover downloads, appends silently
    // without moving the selection, and is promoted to a normal load if the user reaches
    // the end first.
    bool startPrefetchIfWanted();
    void finishPrefetch();
    void commitPrefetch(bool promoted);
    void startJob(Job job);
    void runJob();
    void commitJob(bool isPrefetch = false, bool promoted = false);
    void joinJob();
    void updateCoverQueue();
    void startCover();
    void loadDefault();
    void loadCachedCards();
    void saveHistory();
    void saveLater();
    void saveSearchHistory();
    void rememberHistory(const VideoCard &card);
    void activateUtility();
    std::vector<VideoCard> &activeCards();
    const std::vector<VideoCard> &activeCards() const;
    void startRecommend();
    void startHots();
    void startSearch();
    void startDetail(const VideoCard &card);
    void startComments();
    void loadNextPage();
    bool loadPrevPage();
    void browsePrev();
    size_t homeColumns() const;
    size_t browseColumns(const BrowseRoute &frame) const;
    enum class PageDirection { Replace = 0, Forward = 1, Backward = -1 };
    void commitHomeFeed(std::vector<VideoCard> &feed, SlidingWindow &window,
                        int &nextPage, bool &hasMore, bool isPrefetch, bool promoted);
    void commitBrowseJob(PageDirection dir, bool isPrefetch, bool promoted);
    void startPlay(const VideoCard &card);
    void stopMusic();
    std::unique_ptr<MusicSession> music_;
    VideoCard selectedDetailCard() const;

    static int workerEntry(SceSize args, void *argp);
    static App *workerApp;

    Preferences preferences_;
    bool hubOpen_ = false;
    int hubSelection_ = 0;
    uint64_t hubLaunchAt_ = 0;  // system time (us) when the launch animation began; 0 = idle
    void openHub();
    int activeMeBackend_ = -1;
    unsigned coverGeneration_ = 0;
    struct CoverRequest { std::string key, url; };
    std::vector<CoverRequest> coverQueue_;
    CoverRequest jobCover_;
    std::vector<uint8_t> stagedCoverBytes_;
    std::string completedCoverKey_;
    bool coverActive_ = false, coverDirty_ = true, coverEnabled_ = false;
    SearchView coverSearchView_ = SearchView::Landing;
    SearchType coverSearchType_ = SearchType::Video;
    bool coverSucceeded_ = false;
    Screen coverScreen_ = Screen::Home;
    Tab coverTab_ = Tab::Recommend;
    size_t coverPage_ = 0, coverDepth_ = 0;

    BrowseRequest jobBrowse_;
#if BILI_EXTENDED_FEATURES
    std::map<std::string, PgcIndexCondition> pgcConditions_;
    std::string jobPgcConditionType_;
    bool stagedPgcConditionOk_ = false;
    PgcIndexCondition stagedPgcCondition_;
#endif
    // Prefetch requests are private to the worker so foreground actions can keep editing job*_.
    bool prefetch_ = false, prefetchPromoted_ = false;
    int pfPage_ = 1;
    std::string pfQuery_;
    SearchType pfSearchType_ = SearchType::Video;
    uint64_t pfGeneration_ = 0;
    BrowseRequest pfBrowse_;
    uint64_t prefetchRetryAt_ = 0;
    BrowsePage stagedBrowse_;
    CommunityWrite jobWrite_, jobHistoryWrite_;
    uint64_t jobRouteId_ = 0;
    BrowseItem jobMedia_;
    VideoCard playbackCard_;
    uint64_t playbackEpisode_ = 0, playbackSeason_ = 0;
    ApiResponse stagedWrite_;
    BrowseItem activeComment_;
    PageDirection jobDirection_ = PageDirection::Replace;
    PageCursor jobBrowseCursor_;
    PageCursor pfBrowseCursor_;
    int seasonLanding_ = 0; // 1: land on first episode after next-window load, -1: last episode after prev-window load
    bool communityInputPending_ = false;
    bool communityLoginPending_ = false, dismissLoginAfterCheck_ = false;
    std::string communityDraft_;
    CommunityWrite inputWrite_;
    NavigationStack navigation_;
    RootRoute &root() { return navigation_.get<RootRoute>(); }
    const RootRoute &root() const { return navigation_.get<RootRoute>(); }
    DetailRoute &detailState() { return navigation_.get<DetailRoute>(); }
    const DetailRoute &detailState() const { return navigation_.get<DetailRoute>(); }
    CommentsRoute &commentsState() { return navigation_.get<CommentsRoute>(); }
    const CommentsRoute &commentsState() const { return navigation_.get<CommentsRoute>(); }
    BrowseRoute &browseState() { return navigation_.get<BrowseRoute>(); }
    const BrowseRoute &browseState() const { return navigation_.get<BrowseRoute>(); }
    CommentUi* commentUi();
    const CommentUi* commentUi() const;
    bool selectedCommentData(CommunityComment& comment, BrowseItem& item) const;
    void commentReply(const CommunityComment& comment, const BrowseRequest& request);
    void commentVote(const CommunityComment& comment, const BrowseRequest& request);
    void commentOpenReplies(const CommunityComment& comment, const BrowseRequest& request);
#ifdef BILI_UI_FIXTURE
    void loadUiFixture();
#endif
    void pushBrowse(BrowseRoute page);
    void pushCommentActions(const BrowseItem &item);
    void clearAccountPages();
    void commitCommunityWrite();
#if BILI_EXTENDED_FEATURES
    void syncPgcModuleView(BrowseRoute &frame);
    void initPgcFilterTabSelections(BrowseRoute &frame, const std::string &indexType);
    void requestPgcCondition(const std::string &indexType);
    void openPgcFilterShortcut();
#endif

    BilibiliApi api_;
    CommunityService communityService_{api_};
    SearchService searchService_{api_};
    SessionStore sessions_{"session.json"};
    AuthService authService_{api_, sessions_};
    AuthView authView_, stagedAuth_;
    AppError jobTypedError_, authError_;
    std::string jobAuthKey_;
    uint64_t authPollAt_ = 0;
    bool sessionCheckPending_ = false;
    bool pendingBack_ = false;
    bool loginRefreshPending_ = false;
    uint64_t searchGeneration_ = 0, jobSearchGeneration_ = 0, stagedSearchGeneration_ = 0;

    int recommendPage_ = 1;
    int recommendRefreshSeed_ = 1;
    int hotsPage_ = 1;
    int searchPage_ = 1;
    SlidingWindow recommendWindow_;
    SlidingWindow hotsWindow_;
    SlidingWindow searchWindow_;
    std::vector<SearchTopic> stagedSearchTopics_;
    bool recommendHasMore_ = true;
    bool hotsHasMore_ = true;
    bool searchHasMore_ = true;
    bool busy_ = false;
    std::string status_ = "Wiliwili C++17 UI · 正在初始化";

    std::vector<VideoCard> recommend_;
    std::vector<VideoCard> hots_;
    std::vector<VideoCard> search_;
    std::vector<LocalVideo> history_;
    std::vector<LocalVideo> later_;
    std::vector<std::string> searchHistory_;
    std::vector<CommentItem> stagedComments_;
    BiliPlayback playback_{};
    bool playbackReady_ = false;
    bool playbackInDetail_ = false;
    bool playbackAllowMiniReturn_ = false;
    bool playbackPaused_ = false;
    bool urlRefreshed_ = false;
    int playbackQuality_ = 16;
    uint64_t playbackOverlayCid_ = 0;
    PspVideoSettings playerSettings_{16, 1, {16, 0, 0}, 1, 1, 75, 0, 0, 100};

    Job job_ = Job::None;
    Job queuedJob_ = Job::None;
    int jobPage_ = 1;
    int jobCommentNext_ = 0;
    int stagedCommentNext_ = 0;
    bool stagedCommentsEnd_ = true;
    bool stagedHasMore_ = false;
    enum class PendingAction { None, Comments, MoreComments };
    PendingAction pendingAction_ = PendingAction::None;
    std::string jobQuery_;
    SearchType jobSearchType_ = SearchType::Video;
    VideoCard jobCard_{};
    int jobResult_ = -1;
    std::string jobError_;
    bool jobFinished_ = false;
    SceUID worker_ = -1;
    std::unique_ptr<UpdateController> update_;
    SceUID updateThread_ = -1;
    std::string updateVersion_;
    std::string noticeKind_;
    std::vector<std::string> noticeLog_;
    void openUpdate();
    void startUpdateJob(bool install);
    void joinUpdateThread();
    static int updateEntry(SceSize, void*);
    bool workerStarted_ = false;

    std::vector<VideoCard> stagedCards_;
    VideoDetailView stagedDetail_;
    BiliPlayback stagedPlayback_{};
};

} // namespace pspapp
