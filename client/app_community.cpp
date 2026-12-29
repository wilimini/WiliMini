#include "app.hpp"
#include <algorithm>
#include <cstdio>

namespace pspapp {
namespace {
BrowseItem destination(BrowseKind kind, const std::string &title,
                       const std::string &id = {},
                       const std::string &aux = {}) {
  BrowseItem item;
  item.title = title;
  item.next = {kind, id, aux, {}, title};
  return item;
}
} // namespace
void App::pushBrowse(BrowseRoute page) {
  navigation_.push(std::move(page));
  coverDirty_ = true;
}
void App::openBrowse(BrowseRequest request) {
  if (busy())
    return;
  if (request.kind == BrowseKind::Discover && atTabRoot()) {
    setTab(Tab::Discover);
    return;
  }
  BrowseRoute frame;
  frame.page.request = std::move(request);
  frame.page.title = frame.page.request.title.empty()
                         ? browseTitle(frame.page.request.kind)
                         : frame.page.request.title;
  pushBrowse(std::move(frame));
  browseRefresh();
}
void App::browseRefresh() {
  if (busy() || !hasBrowse())
    return;
  auto &frame = browseState();
#if BILI_EXTENDED_FEATURES
  if (frame.pgcFilter.open) {
    pgcFilterReset();
    return;
  }
#endif
  if (frame.page.request.kind == BrowseKind::Text ||
      frame.page.request.kind == BrowseKind::Image ||
      frame.page.request.kind == BrowseKind::CommentActions ||
      frame.page.request.kind == BrowseKind::VideoCollection)
    return;
  jobBrowse_ = frame.page.request;
  if (jobBrowse_.kind != BrowseKind::Season || frame.page.items.empty())
    jobBrowse_.page = 1;
  jobBrowse_.cursor.clear();
#if BILI_EXTENDED_FEATURES
  jobPgcConditionType_.clear();
  stagedPgcConditionOk_ = false;
  if (jobBrowse_.kind == BrowseKind::PgcIndex) {
    const auto query = parsePgcIndexUrl(jobBrowse_.aux);
    const std::string indexType = query.at("index_type");
    if (pgcConditions_.find(indexType) == pgcConditions_.end())
      jobPgcConditionType_ = indexType;
  }
#endif
  // aux identifies the root/area/session type; pagination must not overwrite it
  // in the stored route.
  jobBrowseCursor_ = {jobBrowse_.page, jobBrowse_.cursor, jobBrowse_.aux, 0, true};
  jobDirection_ = PageDirection::Replace;
  seasonLanding_ = 0;
  frame.error = {};
  startJob(Job::Browse);
}
void App::browseMore() {
  if (busy() || !hasBrowse() || pgcFilterOpen() ||
      !browseState().page.hasMore)
    return;
  auto &frame = browseState();
  // The prefetch for this page is still in flight: show the normal loading state and wait.
  if (prefetch_ && !prefetchPromoted_ && job_ == Job::Browse &&
      jobRouteId_ == navigation_.current().id) {
    prefetchPromoted_ = true;
    return;
  }
  jobBrowse_ = frame.page.request;
  ++jobBrowse_.page;
  jobBrowse_.cursor = frame.page.nextCursor;
  if (jobBrowse_.kind == BrowseKind::Notifications ||
      jobBrowse_.kind == BrowseKind::History)
    jobBrowse_.aux = frame.page.nextAux;
#if BILI_EXTENDED_FEATURES
  jobPgcConditionType_.clear();
  stagedPgcConditionOk_ = false;
#endif
  jobBrowseCursor_ = {jobBrowse_.page, jobBrowse_.cursor, jobBrowse_.aux, 0, true};
  jobDirection_ = PageDirection::Forward;
  seasonLanding_ = 0;
  frame.error = {};
  startJob(Job::Browse);
}
void App::browsePrev() {
  if (busy() || !hasBrowse() || pgcFilterOpen())
    return;
  auto &frame = browseState();
  const PageCursor *prev = frame.window.prevRequest();
  if (!prev)
    return;
  jobBrowse_ = frame.page.request;
  jobBrowse_.page = prev->page;
  jobBrowse_.cursor = prev->cursor;
  jobBrowse_.aux = prev->aux;
#if BILI_EXTENDED_FEATURES
  jobPgcConditionType_.clear();
  stagedPgcConditionOk_ = false;
#endif
  jobBrowseCursor_ = *prev;
  jobDirection_ = PageDirection::Backward;
  seasonLanding_ = 0;
  frame.error = {};
  startJob(Job::Browse);
}
size_t App::browseColumns(const BrowseRoute &frame) const {
  return isPgcPosterPage(frame.page.request.kind) ? 4 :
      preferences_.homeStyle == HomeStyle::Tiles && isVideoListPage(frame.page) ? 2 : 1;
}
void App::browseMove(int dx, int dy) {
  if (!hasBrowse())
    return;
  auto &frame = browseState();
#if BILI_EXTENDED_FEATURES
  if (frame.pgcFilter.open) {
    pgcFilterMove(dx, dy);
    return;
  }
#endif
  if (frame.page.request.kind == BrowseKind::Text) {
    frame.scroll =
        std::max(0, std::min(browseState().scrollLimit,
                             frame.scroll +
                                 (dy ? dy : dx) * (preferences_.bodySize + 4)));
    return;
  }
  if (frame.page.request.kind == BrowseKind::Season && dx) {
    for (size_t i = 0; i < frame.page.items.size(); ++i)
      if ((dx > 0 && frame.page.items[i].next.kind == BrowseKind::Text) ||
          (dx < 0 && frame.page.items[i].next.kind == BrowseKind::Episode)) {
        frame.selection = i;
        return;
      }
  }
  if (frame.page.request.kind == BrowseKind::Season && dy && !busy() &&
      frame.selection < frame.page.items.size() &&
      frame.page.items[frame.selection].next.kind == BrowseKind::Episode) {
    size_t firstEp = std::string::npos, lastEp = std::string::npos, localEps = 0;
    for (size_t i = 0; i < frame.page.items.size(); ++i) {
      if (frame.page.items[i].next.kind == BrowseKind::Episode) {
        if (firstEp == std::string::npos) firstEp = i;
        lastEp = i;
        ++localEps;
      }
    }
    if (dy > 0 && frame.selection == lastEp &&
        frame.page.episodeOffset + localEps < frame.page.totalEpisodes) {
      jobBrowse_ = frame.page.request;
      jobBrowse_.page = std::max(1, frame.page.request.page) + 1;
      jobDirection_ = PageDirection::Replace;
      seasonLanding_ = 1;
      frame.error = {};
      startJob(Job::Browse);
      return;
    }
    if (dy < 0 && frame.selection == firstEp && frame.page.episodeOffset > 0) {
      jobBrowse_ = frame.page.request;
      jobBrowse_.page = std::max(1, frame.page.request.page - 1);
      jobDirection_ = PageDirection::Replace;
      seasonLanding_ = -1;
      frame.error = {};
      startJob(Job::Browse);
      return;
    }
  }
  if (frame.page.request.kind == BrowseKind::DynamicFeed &&
      !frame.page.upList.empty()) {
    if (!frame.dynamicUpFocus && dx < 0) {
      frame.dynamicUpFocus = true;
      frame.confirmingDelete = false;
      return;
    }
    if (frame.dynamicUpFocus) {
      if (dx > 0 && !frame.page.items.empty()) {
        frame.dynamicUpFocus = false;
        frame.confirmingDelete = false;
        return;
      }
      if (dy != 0) {
        frame.dynamicUpSelection = static_cast<size_t>(std::clamp(
            static_cast<int>(frame.dynamicUpSelection) + dy, 0,
            static_cast<int>(frame.page.upList.size()) - 1));
        frame.confirmingDelete = false;
      }
      return;
    }
  }
  const int columns = static_cast<int>(browseColumns(frame));
  const int movement = dy * columns + (columns > 1 ? dx : 0);
  if (!movement)
    return;
  if (dy < 0 && frame.page.request.kind != BrowseKind::Season &&
      frame.selection < static_cast<size_t>(columns) &&
      frame.window.canStepBack()) {
    if (!busy() && !frame.error)
      browsePrev();
    return;
  }
  const size_t count = frame.page.items.size();
  if (count)
    frame.selection = static_cast<size_t>(
        std::clamp(static_cast<int>(frame.selection) + movement, 0, static_cast<int>(count) - 1));
  frame.confirmingDelete = false;
  if (dy > 0 && frame.selection + columns >= count && frame.page.hasMore && !frame.error)
    browseMore();
}
void App::browseBack() {
  back();
}
void App::browseActivate() {
  if (busy() || !hasBrowse())
    return;
  auto &frame = browseState();
#if BILI_EXTENDED_FEATURES
  if (frame.pgcFilter.open) {
    pgcFilterApply();
    return;
  }
#endif
  if (frame.error.kind == ErrorKind::LoginRequired ||
      frame.error.kind == ErrorKind::SessionExpired) {
    communityLoginPending_ = true;
    openLogin();
    return;
  }
  if (frame.page.request.kind == BrowseKind::DynamicFeed &&
      frame.dynamicUpFocus && !frame.page.upList.empty()) {
    if (frame.dynamicUpSelection < frame.page.upList.size()) {
      jobBrowse_ = frame.page.upList[frame.dynamicUpSelection].next;
      jobBrowseCursor_ = {jobBrowse_.page, jobBrowse_.cursor, jobBrowse_.aux, 0, true};
      jobDirection_ = PageDirection::Replace;
      seasonLanding_ = 0;
      frame.selection = 0;
      frame.scroll = 0;
      frame.dynamicUpFocus = false;
      frame.error = {};
      startJob(Job::Browse);
    }
    return;
  }
  if (frame.selection >= frame.page.items.size())
    return;
  const BrowseItem item = frame.page.items[frame.selection];
  if (frame.page.request.kind == BrowseKind::ChooseCollection) {
    CommunityWrite w;
    w.action = CommunityAction::Collect;
    w.id = item.next.id;
    w.oid = frame.page.request.id;
    w.undo = item.duration != 0;
    communityWrite(w);
    return;
  }
  if (frame.page.request.kind == BrowseKind::VideoCollection) {
    VideoCard card;
    card.bvid = item.bvid;
    card.aid = item.aid;
    card.cid = item.cid;
    card.title = item.next.title.empty() ? item.title : item.next.title;
    card.duration = item.duration;
    navigation_.pop();
    coverDirty_ = true;
    if (screen() == Screen::Detail) {
      auto &detail = detailState();
      if ((card.aid && detail.detail.card.aid == card.aid) ||
          (!card.bvid.empty() && detail.detail.card.bvid == card.bvid)) {
        status_ = "已返回当前视频详情";
        return;
      }
      card.author = detail.detail.card.author;
      card.mid = detail.detail.card.mid;
      detail = DetailRoute{};
      detail.detail.card = card;
      jobCard_ = card;
      startJob(Job::Detail);
      return;
    }
    startDetail(card);
    return;
  }
  if (frame.page.request.kind == BrowseKind::VideoActions) {
    if (item.next.id == "video-like") {
      CommunityWrite w;
      w.action = CommunityAction::LikeVideo;
      w.id = frame.page.request.id;
      w.undo = frame.page.videoLiked;
      communityWrite(w);
      return;
    }
    if (item.next.id == "video-triple") {
      CommunityWrite w;
      w.action = CommunityAction::TripleVideo;
      w.id = frame.page.request.id;
      communityWrite(w);
      return;
    }
    if (item.next.id == "video-coin-1" || item.next.id == "video-coin-2") {
      CommunityWrite w;
      w.action = CommunityAction::CoinVideo;
      w.id = frame.page.request.id;
      w.multiply = item.next.id == "video-coin-2" ? 2 : 1;
      communityWrite(w);
      return;
    }
    if (item.next.id == "video-coin-done") {
      status_ = "已达投币上限";
      return;
    }
    if (item.next.id == "restart") {
      browseBack();
      requestPlayback(true);
      return;
    }
    if (item.next.id == "local-later") {
      toggleLater();
      return;
    }
    if (item.next.id == "cloud-later") {
      CommunityWrite w;
      w.action = frame.page.followed ? CommunityAction::WatchLaterDelete
                                     : CommunityAction::WatchLaterAdd;
      w.id = frame.page.request.id;
      communityWrite(w);
      return;
    }
  }
  if (frame.page.request.kind == BrowseKind::CommentActions)
    activeComment_ = frame.context;
  if (frame.page.request.kind == BrowseKind::CommentActions) {
    if (item.next.id == "read") {
      BrowseRoute text;
      text.page.request = item.next;
      text.page.title = item.title;
      text.page.description = item.text;
      pushBrowse(std::move(text));
      return;
    }
    const auto &c = activeComment_.comment;
    if (frame.selection == 0) {
      auto r = BrowseRequest{BrowseKind::Replies,
                             frame.page.request.aux,
                             c.root.empty() || c.root == "0" ? c.id : c.root,
                             {},
                             "评论回复"};
      r.type = frame.page.request.type;
      openBrowse(r);
    } else if (frame.selection == 1) {
      inputWrite_ = {};
      inputWrite_.action = CommunityAction::AddComment;
      inputWrite_.oid = frame.page.request.aux;
      inputWrite_.type = frame.page.request.type;
      inputWrite_.parent = c.id;
      inputWrite_.root = c.root.empty() || c.root == "0" ? c.id : c.root;
      if (!sessions_.current().valid()) {
        communityLoginPending_ = true;
        openLogin();
        return;
      }
      communityInputPending_ = true;
    } else if (frame.selection == 2 || frame.selection == 3) {
      CommunityWrite w;
      w.action = frame.selection == 2 ? CommunityAction::LikeComment
                                      : CommunityAction::HateComment;
      w.oid = frame.page.request.aux;
      w.id = c.id;
      w.type = frame.page.request.type;
      w.undo = c.action == (frame.selection == 2 ? 1 : 2);
      communityWrite(w);
    } else if (frame.selection == 4)
      openBrowse(item.next);
    else {
      if (!browseState().confirmingDelete) {
        browseState().confirmingDelete = true;
        status_ = "再次按 " + std::string(preferences_.confirmButton()) + " 删除这条评论，" +
                  preferences_.backButton() + " 取消";
        return;
      }
      CommunityWrite w;
      w.action = CommunityAction::DeleteComment;
      w.oid = frame.page.request.aux;
      w.id = c.id;
      w.type = frame.page.request.type;
      communityWrite(w);
    }
    return;
  }
  if (item.next.kind == BrowseKind::Video) {
    VideoCard card;
    card.bvid = item.bvid;
    card.aid = item.aid;
    card.cid = item.cid;
    card.title = item.title;
    card.author = item.subtitle;
    card.picture = item.picture;
    card.duration = item.duration;
    card.startMs = item.startMs;
    // Notifications can identify a video by aid. Resolve that through the
    // detail API too.
    if (card.bvid.empty() && card.aid)
      card.bvid = "av" + std::to_string(card.aid);
    if (!card.bvid.empty())
      startDetail(card);
    return;
  }
  if (item.next.kind == BrowseKind::CommentActions) {
    pushCommentActions(item);
    return;
  }
  if (item.next.kind == BrowseKind::Image) {
    BrowseRoute image;
    image.page.request = item.next;
    image.page.title = item.title;
    image.context = item;
    image.page.description = "community_image_" + item.next.id;
    pushBrowse(std::move(image));
    return;
  }
  if (item.next.kind == BrowseKind::Text) {
    BrowseRoute text;
    text.page.request = item.next;
    text.page.title = item.title;
    text.page.description = item.text;
    pushBrowse(std::move(text));
    return;
  }
  if (item.next.kind == BrowseKind::Episode ||
      item.next.kind == BrowseKind::LiveStream) {
    jobMedia_ = item;
    playbackPaused_ = false;
    startJob(Job::CommunityPlay);
    return;
  }
  openBrowse(item.next);
}
void App::pushCommentActions(const BrowseItem &item) {
  activeComment_ = item;
  BrowseRoute actions;
  actions.page.request = item.next;
  actions.page.title = "评论操作";
  actions.context = item;
  actions.page.description =
      item.comment.author + "：" + item.comment.message;
  actions.page.items = {
      destination(BrowseKind::Replies, "查看回复"),
      destination(BrowseKind::Text, "回复评论"),
      destination(BrowseKind::Text,
                  item.comment.action == 1 ? "取消点赞" : "点赞"),
      destination(BrowseKind::Text,
                  item.comment.action == 2 ? "取消点踩" : "点踩"),
      destination(BrowseKind::Space, "作者空间", item.comment.mid)};
  if (item.comment.mid == sessions_.current().mid)
    actions.page.items.push_back(
        destination(BrowseKind::Text, "删除我的评论"));
  auto read = destination(BrowseKind::Text, "阅读评论全文", "read");
  read.text = item.comment.message;
  actions.page.items.push_back(std::move(read));
  pushBrowse(std::move(actions));
}
void App::commentActions() {
  if (busy() || commentsState().items.empty())
    return;
  commentsState().selected = std::min(commentsState().selected, commentsState().items.size() - 1);
  const auto &c = commentsState().items[commentsState().selected];
  BrowseItem item;
  item.comment = {std::to_string(c.id),
                  c.root,
                  c.parent,
                  c.mid,
                  c.author,
                  c.message,
                  c.like,
                  c.replies,
                  c.action};
  item.next = {BrowseKind::CommentActions,
               std::to_string(c.id),
               std::to_string(detailState().detail.card.aid),
               {},
               "评论操作"};
  pushCommentActions(item);
}
void App::selectComment(int direction) {
  if (commentsState().items.empty())
    return;
  commentsState().selected = static_cast<size_t>(
      std::max(0, std::min(static_cast<int>(commentsState().items.size()) - 1,
                           static_cast<int>(commentsState().selected) + direction)));
}
void App::beginComment() {
  if (busy())
    return;
  inputWrite_ = {};
  inputWrite_.action = CommunityAction::AddComment;
  if (screen() == Screen::Comments)
    inputWrite_.oid = std::to_string(detailState().detail.card.aid);
  else if (hasBrowse()) {
    const auto &r = browseState().page.request;
    if (r.kind != BrowseKind::Comments && r.kind != BrowseKind::Replies)
      return;
    inputWrite_.oid = r.id;
    inputWrite_.type = r.type;
    if (r.kind == BrowseKind::Replies) {
      inputWrite_.root = r.aux;
      inputWrite_.parent = r.aux;
    }
  } else
    return;
  if (!sessions_.current().valid()) {
    communityLoginPending_ = true;
    openLogin();
    return;
  }
  communityInputPending_ = true;
}
void App::beginMessage() {
  if (busy() || !hasBrowse() ||
      browseState().page.request.kind != BrowseKind::Conversation)
    return;
  inputWrite_ = {};
  inputWrite_.action = CommunityAction::SendMessage;
  inputWrite_.id = browseState().page.request.id;
  if (!sessions_.current().valid()) {
    communityLoginPending_ = true;
    openLogin();
    return;
  }
  communityInputPending_ = true;
}
void App::submitCommunityInput(const std::string &text) {
  communityInputPending_ = false;
  if (text.empty())
    return;
  communityDraft_ = text;
  inputWrite_.text = text;
  communityWrite(inputWrite_);
}
void App::communityWrite(CommunityWrite request) {
  if (busy())
    return;
  if (!sessions_.current().valid()) {
    communityLoginPending_ = true;
    openLogin();
    return;
  }
  jobWrite_ = std::move(request);
  startJob(Job::CommunityWrite);
}
void App::openVideoActions() {
  if (screen() == Screen::Detail && detailState().detail.card.aid)
    openBrowse({BrowseKind::VideoActions, std::to_string(detailState().detail.card.aid)});
}
void App::openVideoCollection() {
  if (screen() != Screen::Detail)
    return;
  const auto &state = detailState();
  const auto &col = state.detail.collection;
  if (col.episodes.empty())
    return;
  BrowseRoute frame;
  frame.page.request = {BrowseKind::VideoCollection,
                        std::to_string(state.detail.card.aid),
                        {},
                        {},
                        col.title.empty() ? "合集" : ("合集 · " + col.title)};
  frame.page.title = frame.page.request.title;
  const int total = col.totalCount > 0 ? col.totalCount : static_cast<int>(col.episodes.size());
  frame.page.items.reserve(col.episodes.size());
  for (size_t i = 0; i < col.episodes.size(); ++i) {
    const auto &ep = col.episodes[i];
    BrowseItem item;
    const size_t num = col.windowOffset + i + 1;
    item.title = std::to_string(num) + ". " + ep.title;
    std::string note;
    if (static_cast<int>(i) == col.currentIndex)
      note = "当前播放";
    if (!ep.section.empty()) {
      if (!note.empty()) note += " · ";
      note += ep.section;
    }
    if (ep.duration > 0) {
      char dur[24];
      const int h = ep.duration / 3600;
      const int m = (ep.duration % 3600) / 60;
      const int s = ep.duration % 60;
      if (h > 0) std::snprintf(dur, sizeof(dur), "%d:%02d:%02d", h, m, s);
      else std::snprintf(dur, sizeof(dur), "%d:%02d", m, s);
      if (!note.empty()) note += " · ";
      note += dur;
    }
    if (note.empty()) note = "共 " + std::to_string(total) + " 集";
    item.subtitle = std::move(note);
    item.bvid = ep.bvid;
    item.aid = ep.aid;
    item.cid = ep.cid;
    item.duration = ep.duration;
    item.next = {BrowseKind::Video, ep.bvid, {}, {}, ep.title};
    frame.page.items.push_back(std::move(item));
  }
  if (state.collectionCursor >= 0 &&
      static_cast<size_t>(state.collectionCursor) < frame.page.items.size()) {
    frame.selection = static_cast<size_t>(state.collectionCursor);
  } else if (col.currentIndex >= 0 &&
             static_cast<size_t>(col.currentIndex) < frame.page.items.size()) {
    frame.selection = static_cast<size_t>(col.currentIndex);
  }
  pushBrowse(std::move(frame));
  status_ = "合集 · 共 " + std::to_string(total) + " 集 · " +
            std::string(preferences_.confirmButton()) + " 切换视频";
}
void App::communityShortcut() {
  if (screen() == Screen::Mine) {
    openBrowse({BrowseKind::Personal});
    return;
  }
  if (hasBrowse()) {
    const auto kind = browseState().page.request.kind;
    if (kind == BrowseKind::DynamicDetail) {
      CommunityWrite w;
      w.action = CommunityAction::LikeDynamic;
      w.id = browseState().page.request.id;
      w.undo = browseState().page.followed;
      communityWrite(w);
    } else if (kind == BrowseKind::Conversation)
      beginMessage();
    else if (kind == BrowseKind::Comments || kind == BrowseKind::Replies)
      beginComment();
    else if (kind == BrowseKind::Space || kind == BrowseKind::Season) {
      CommunityWrite w;
      w.action = kind == BrowseKind::Space ? CommunityAction::Follow
                                           : CommunityAction::FollowSeason;
      w.id = browseState().page.request.id;
      w.undo = browseState().page.followed;
      communityWrite(w);
#if BILI_EXTENDED_FEATURES
    } else if (kind == BrowseKind::Bangumi || kind == BrowseKind::Cinema) {
      openPgcFilterShortcut();
    } else if (kind == BrowseKind::PgcIndex) {
      if (browseState().pgcFilter.open)
        pgcFilterCloseOverlay();
      else
        pgcFilterOpenOverlay();
#endif
    } else if (kind == BrowseKind::VideoCollection &&
               !browseState().page.request.id.empty() &&
               browseState().page.request.id != "0") {
      openBrowse({BrowseKind::VideoActions, browseState().page.request.id});
    } else if (kind == BrowseKind::WatchLater &&
               browseState().selection <
                   browseState().page.items.size()) {
      CommunityWrite w;
      w.action = CommunityAction::WatchLaterDelete;
      w.id = std::to_string(
          browseState().page.items[browseState().selection].aid);
      communityWrite(w);
    }
  }
}
void App::clearAccountPages() {
  // Drop private page instances as well as their navigation history.
  const bool login = screen() == Screen::Login;
  const bool hadBrowse = navigation_.find<BrowseRoute>() != nullptr;
  navigation_.clearChildren();
  if (hadBrowse) {
    root().tab = Tab::Mine;
    root().selection = 0;
  }
  navigation_.current().focus = FocusArea::Content;
  if (login) navigation_.push<LoginRoute>();
  communityDraft_.clear();
  communityInputPending_ = false;
  communityLoginPending_ = false;
  activeComment_ = {};
  jobWrite_ = {};
  inputWrite_ = {};
}
void App::commitCommunityWrite() {
  communityDraft_.clear();
  if (hasBrowse()) browseState().confirmingDelete = false;
  auto update = [&](CommunityComment &c) {
    if (c.id != jobWrite_.id)
      return;
    if (jobWrite_.action == CommunityAction::LikeComment ||
        jobWrite_.action == CommunityAction::HateComment)
      updateCommentVote(c.likes, c.action,
                        jobWrite_.action == CommunityAction::LikeComment,
                        jobWrite_.undo);
  };
  update(activeComment_.comment);
  for (auto &entry : navigation_.entries()) {
    auto *page = std::get_if<BrowseRoute>(&entry.state);
    if (!page) continue;
    auto &frame = *page;
    update(frame.context.comment);
    for (auto &item : frame.page.items) {
      update(item.comment);
      if (!item.comment.id.empty()) {
        item.subtitle = std::to_string(item.comment.likes) + " 赞 · " +
                        std::to_string(item.comment.replies) + " 回复";
        ++frame.contentVersion;
      }
    }
    if (jobWrite_.action == CommunityAction::DeleteComment) {
      for (size_t idx = frame.page.items.size(); idx > 0; --idx) {
        if (frame.page.items[idx - 1].comment.id == jobWrite_.id) {
          frame.page.items.erase(frame.page.items.begin() + static_cast<std::ptrdiff_t>(idx - 1));
          frame.window.notifyRemoved(idx - 1);
          ++frame.contentVersion;
        }
      }
    }
  }
  for (auto &entry : navigation_.entries()) {
    auto *page = std::get_if<CommentsRoute>(&entry.state);
    if (!page) continue;
    for (auto &c : page->items)
      if (std::to_string(c.id) == jobWrite_.id &&
          (jobWrite_.action == CommunityAction::LikeComment ||
           jobWrite_.action == CommunityAction::HateComment)) {
        updateCommentVote(c.like, c.action,
                          jobWrite_.action == CommunityAction::LikeComment,
                          jobWrite_.undo);
        ++page->contentVersion;
      }
    if (jobWrite_.action == CommunityAction::DeleteComment) {
      for (size_t idx = page->items.size(); idx > 0; --idx) {
        if (std::to_string(page->items[idx - 1].id) == jobWrite_.id) {
          page->items.erase(page->items.begin() + static_cast<std::ptrdiff_t>(idx - 1));
          page->window.notifyRemoved(idx - 1);
          ++page->contentVersion;
        }
      }
    }
  }
  if (jobWrite_.action == CommunityAction::DeleteComment) {
    if (screen() == Screen::Browse)
      browseBack();
  } else if (jobWrite_.action == CommunityAction::AddComment ||
             jobWrite_.action == CommunityAction::SendMessage) {
    if (screen() == Screen::Comments)
      requestComments();
    else if (screen() == Screen::Browse) {
      if (browseState().page.request.kind == BrowseKind::CommentActions)
        browseBack();
      if (screen() == Screen::Browse)
        browseRefresh();
      else if (screen() == Screen::Comments)
        requestComments();
    }
  } else if (hasBrowse() &&
             browseState().page.request.kind ==
                 BrowseKind::CommentActions) {
    browseState().context = activeComment_;
    auto &items = browseState().page.items;
    items[2].title = activeComment_.comment.action == 1 ? "取消点赞" : "点赞";
    items[3].title = activeComment_.comment.action == 2 ? "取消点踩" : "点踩";
  }
  if (jobWrite_.action == CommunityAction::LikeVideo ||
      jobWrite_.action == CommunityAction::CoinVideo ||
      jobWrite_.action == CommunityAction::TripleVideo) {
    for (auto &entry : navigation_.entries()) {
      auto *page = std::get_if<DetailRoute>(&entry.state);
      if (!page || std::to_string(page->detail.card.aid) != jobWrite_.id)
        continue;
      if (jobWrite_.action == CommunityAction::LikeVideo) {
        page->liked = !jobWrite_.undo;
        if (jobWrite_.undo) {
          if (page->detail.like > 0) --page->detail.like;
        } else {
          ++page->detail.like;
        }
      } else if (jobWrite_.action == CommunityAction::CoinVideo) {
        const int add = jobWrite_.multiply == 2 ? 2 : 1;
        page->coins = std::min(2, page->coins + add);
        page->detail.coin += static_cast<uint64_t>(add);
      } else {
        if (!page->liked) { page->liked = true; ++page->detail.like; }
        if (page->coins < 2) {
          const int add = 2 - page->coins;
          page->coins = 2;
          page->detail.coin += static_cast<uint64_t>(add);
        }
        if (!page->fav) { page->fav = true; ++page->detail.favorite; }
      }
    }
  }
  if (jobWrite_.action == CommunityAction::LikeVideo ||
      jobWrite_.action == CommunityAction::CoinVideo ||
      jobWrite_.action == CommunityAction::TripleVideo ||
      jobWrite_.action == CommunityAction::LikeDynamic ||
      jobWrite_.action == CommunityAction::Follow ||
      jobWrite_.action == CommunityAction::FollowSeason ||
      jobWrite_.action == CommunityAction::Collect ||
      jobWrite_.action == CommunityAction::WatchLaterAdd ||
      jobWrite_.action == CommunityAction::WatchLaterDelete) {
    if (screen() == Screen::Browse)
      browseRefresh();
  }
  if (jobWrite_.action == CommunityAction::LikeVideo)
    status_ = jobWrite_.undo ? "已取消点赞" : "已点赞";
  else if (jobWrite_.action == CommunityAction::CoinVideo)
    status_ = jobWrite_.multiply == 2 ? "已投 2 币" : "已投 1 币";
  else if (jobWrite_.action == CommunityAction::TripleVideo)
    status_ = "一键三连成功";
  else
    status_ = "操作成功";
}

std::string App::authCsrf() const {
  const auto &c = sessions_.current().cookies;
  const auto p = c.find("bili_jct=");
  if (p == std::string::npos) return {};
  const auto e = c.find(';', p + 9);
  return c.substr(p + 9, e == std::string::npos ? std::string::npos : e - (p + 9));
}

void App::toggleDetailLike(uint64_t nowUs) {
  if (screen() != Screen::Detail || !detailState().loaded || !detailState().detail.card.aid)
    return;
  auto &state = detailState();
  state.likePulseKind = 1;
  state.likePulseUntilUs = nowUs + 350000ULL;
  state.likePulsePct = 100;
  if (!sessions_.current().valid()) {
    status_ = "请先登录后点赞";
    return;
  }
  CommunityWrite w;
  w.action = CommunityAction::LikeVideo;
  w.id = std::to_string(state.detail.card.aid);
  w.undo = state.liked;
  communityWrite(w);
}

void App::triggerDetailTriple(uint64_t nowUs) {
  if (screen() != Screen::Detail || !detailState().loaded || !detailState().detail.card.aid)
    return;
  auto &state = detailState();
  state.likePulseKind = 2;
  state.likePulseUntilUs = nowUs + 700000ULL;
  state.likePulsePct = 100;
  if (!sessions_.current().valid()) {
    status_ = "请先登录后一键三连";
    return;
  }
  CommunityWrite w;
  w.action = CommunityAction::TripleVideo;
  w.id = std::to_string(state.detail.card.aid);
  communityWrite(w);
}

void App::updateDetailLikeHold(bool confirmHeld, uint64_t nowUs) {
  if (screen() != Screen::Detail) return;
  auto &state = detailState();
  if (state.likePulseUntilUs > nowUs) {
    const uint64_t total = state.likePulseKind == 2 ? 700000ULL : 350000ULL;
    const uint64_t rem = state.likePulseUntilUs - nowUs;
    state.likePulsePct = static_cast<int>(std::min<uint64_t>(100ULL, (rem * 100ULL) / total));
  } else {
    state.likePulsePct = 0;
    state.likePulseKind = 0;
    state.likePulseUntilUs = 0;
  }
  if (!preferences_.shellLayout() || state.action != 1 || busy()) {
    state.likeHolding = false;
    state.likeHoldPct = 0;
    if (!confirmHeld) state.likeHoldConsumed = false;
    return;
  }
  if (confirmHeld) {
    if (!state.likeHolding && !state.likeHoldConsumed) {
      state.likeHolding = true;
      state.likeHoldStartUs = nowUs;
      state.likeHoldPct = 0;
    } else if (state.likeHolding) {
      const uint64_t elapsed = nowUs >= state.likeHoldStartUs ? (nowUs - state.likeHoldStartUs) : 0;
      if (elapsed >= 1200000ULL) {
        state.likeHolding = false;
        state.likeHoldConsumed = true;
        state.likeHoldPct = 0;
        triggerDetailTriple(nowUs);
      } else if (elapsed >= 220000ULL) {
        state.likeHoldPct = static_cast<int>(
            std::min<uint64_t>(100ULL, ((elapsed - 220000ULL) * 100ULL) / 980000ULL));
        if (state.likeHoldPct < 1) state.likeHoldPct = 1;
      }
    }
  } else {
    if (state.likeHolding) {
      const uint64_t elapsed = nowUs >= state.likeHoldStartUs ? (nowUs - state.likeHoldStartUs) : 0;
      state.likeHolding = false;
      state.likeHoldPct = 0;
      if (elapsed < 300000ULL) toggleDetailLike(nowUs);
    }
    state.likeHoldConsumed = false;
  }
}

#if BILI_EXTENDED_FEATURES
// ---- PGC modules & filter overlay (mirrors wiliwili HomeBangumi / PGCIndexActivity) ----------
void App::syncPgcModuleView(BrowseRoute &frame) {
  if (frame.page.pgcModules.empty())
    return;
  if (frame.pgcModule >= frame.page.pgcModules.size())
    frame.pgcModule = 0;
  const auto &mod = frame.page.pgcModules[frame.pgcModule];
  frame.page.items = mod.items;
  frame.page.hasMore = mod.style == "double_feed" && frame.page.pgcHasMore;
  if (frame.pgcModule < frame.pgcModuleSelections.size())
    frame.selection = frame.page.items.empty()
                          ? 0
                          : std::min(frame.pgcModuleSelections[frame.pgcModule],
                                     frame.page.items.size() - 1);
  else
    frame.selection = 0;
}

void App::pgcSwitchModule(int direction) {
  if (busy() || !hasBrowse() || !direction)
    return;
  auto &frame = browseState();
  const size_t count = frame.page.pgcModules.size();
  if (count <= 1)
    return;
  if (frame.pgcModuleSelections.size() < count)
    frame.pgcModuleSelections.resize(count, 0);
  frame.pgcModuleSelections[frame.pgcModule] = frame.selection;
  frame.pgcModule =
      (frame.pgcModule + count + (direction > 0 ? 1 : count - 1)) % count;
  syncPgcModuleView(frame);
  coverDirty_ = true;
  status_ = frame.page.pgcModules[frame.pgcModule].title;
}

const PgcIndexCondition *
App::pgcCondition(const std::string &indexType) const {
  const auto it = pgcConditions_.find(indexType);
  return it != pgcConditions_.end() ? &it->second : nullptr;
}

std::vector<std::string> App::pgcActiveLabels() const {
  if (!hasBrowse() || browseState().page.request.kind != BrowseKind::PgcIndex)
    return {};
  const auto query = parsePgcIndexUrl(browseState().page.request.aux);
  const auto it = query.find("index_type");
  const std::string indexType = it != query.end() ? it->second : "1";
  return pgcActiveFilterLabels(query, pgcCondition(indexType));
}

void App::initPgcFilterTabSelections(BrowseRoute &frame,
                                     const std::string &indexType) {
  const auto *cond = pgcCondition(indexType);
  if (!cond)
    return;
  const auto currentQuery = parsePgcIndexUrl(frame.page.request.aux);
  auto &sels = frame.pgcFilter.selections[indexType];
  if (currentQuery.at("index_type") == indexType && sels.empty()) {
    sels = pgcSelectionsFromQuery(currentQuery, *cond);
  } else if (sels.size() != cond->filters.size()) {
    sels.assign(cond->filters.size(), 0);
  }
  const int rows = static_cast<int>(cond->filters.size());
  if (rows <= 0) {
    frame.pgcFilter.rowIndex = 0;
    frame.pgcFilter.rowScroll = 0;
  } else {
    frame.pgcFilter.rowIndex = std::max(0, std::min(frame.pgcFilter.rowIndex, rows - 1));
    if (frame.pgcFilter.rowIndex < frame.pgcFilter.rowScroll)
      frame.pgcFilter.rowScroll = frame.pgcFilter.rowIndex;
  }
}

void App::requestPgcCondition(const std::string &indexType) {
  if (busy())
    return;
  jobPgcConditionType_ = indexType;
  stagedPgcConditionOk_ = false;
  startJob(Job::PgcCondition);
}

void App::pgcFilterOpenOverlay() {
  if (busy() || !hasBrowse() ||
      browseState().page.request.kind != BrowseKind::PgcIndex)
    return;
  auto &frame = browseState();
  const auto query = parsePgcIndexUrl(frame.page.request.aux);
  const std::string indexType = query.at("index_type");
  frame.pgcFilter.open = true;
  frame.pgcFilter.tabIndex = pgcIndexTypePosition(indexType);
  frame.pgcFilter.rowIndex = 0;
  frame.pgcFilter.rowScroll = 0;
  frame.pgcFilter.selections.clear();
  if (const auto *cond = pgcCondition(indexType)) {
    frame.pgcFilter.selections[indexType] = pgcSelectionsFromQuery(query, *cond);
  } else {
    requestPgcCondition(indexType);
  }
}

void App::pgcFilterCloseOverlay() {
  if (!hasBrowse())
    return;
  auto &frame = browseState();
  frame.pgcFilter.open = false;
  if (frame.page.request.kind == BrowseKind::PgcIndex && frame.pgcPopOnFilterCancel) {
    navigation_.pop();
    coverDirty_ = true;
    status_ = "已返回";
  }
}

void App::pgcFilterSwitchTab(int direction) {
  if (busy() || !hasBrowse() || !direction)
    return;
  auto &frame = browseState();
  if (!frame.pgcFilter.open)
    return;
  const auto &types = pgcIndexTypes();
  const int count = static_cast<int>(types.size());
  frame.pgcFilter.tabIndex =
      (frame.pgcFilter.tabIndex + count + (direction > 0 ? 1 : count - 1)) %
      count;
  frame.pgcFilter.rowIndex = 0;
  frame.pgcFilter.rowScroll = 0;
  const std::string indexType = types[static_cast<size_t>(frame.pgcFilter.tabIndex)].id;
  if (pgcCondition(indexType)) {
    initPgcFilterTabSelections(frame, indexType);
  } else {
    requestPgcCondition(indexType);
  }
}

void App::pgcFilterMove(int dx, int dy) {
  if (!hasBrowse())
    return;
  auto &frame = browseState();
  if (!frame.pgcFilter.open)
    return;
  const auto &types = pgcIndexTypes();
  const std::string indexType = types[static_cast<size_t>(frame.pgcFilter.tabIndex)].id;
  const auto *cond = pgcCondition(indexType);
  if (!cond || cond->filters.empty())
    return;
  initPgcFilterTabSelections(frame, indexType);
  const int rowCount = static_cast<int>(cond->filters.size());
  constexpr int kVisibleRows = 8;
  if (dy) {
    frame.pgcFilter.rowIndex =
        std::max(0, std::min(rowCount - 1, frame.pgcFilter.rowIndex + dy));
    if (frame.pgcFilter.rowIndex < frame.pgcFilter.rowScroll)
      frame.pgcFilter.rowScroll = frame.pgcFilter.rowIndex;
    else if (frame.pgcFilter.rowIndex >= frame.pgcFilter.rowScroll + kVisibleRows)
      frame.pgcFilter.rowScroll = frame.pgcFilter.rowIndex - kVisibleRows + 1;
  }
  if (dx) {
    const size_t row = static_cast<size_t>(frame.pgcFilter.rowIndex);
    const size_t valueCount = cond->filters[row].values.size();
    if (valueCount > 0) {
      auto &sel = frame.pgcFilter.selections[indexType][row];
      const int next = std::max(0, std::min(static_cast<int>(valueCount) - 1,
                                            static_cast<int>(sel) + dx));
      sel = static_cast<size_t>(next);
    }
  }
}

void App::pgcFilterReset() {
  if (busy() || !hasBrowse())
    return;
  auto &frame = browseState();
  if (!frame.pgcFilter.open)
    return;
  const auto &types = pgcIndexTypes();
  const std::string indexType = types[static_cast<size_t>(frame.pgcFilter.tabIndex)].id;
  const auto *cond = pgcCondition(indexType);
  if (!cond) {
    requestPgcCondition(indexType);
    return;
  }
  frame.pgcFilter.selections[indexType].assign(cond->filters.size(), 0);
  frame.pgcFilter.rowIndex = 0;
  frame.pgcFilter.rowScroll = 0;
  status_ = "已重置筛选项";
}

void App::pgcFilterApply() {
  if (busy() || !hasBrowse())
    return;
  auto &frame = browseState();
  if (!frame.pgcFilter.open)
    return;
  const auto &types = pgcIndexTypes();
  const std::string indexType = types[static_cast<size_t>(frame.pgcFilter.tabIndex)].id;
  const auto *cond = pgcCondition(indexType);
  if (!cond) {
    requestPgcCondition(indexType);
    return;
  }
  initPgcFilterTabSelections(frame, indexType);
  const auto query =
      pgcQueryFromSelections(*cond, frame.pgcFilter.selections[indexType]);
  frame.page.request.aux = serializePgcIndexParams(query);
  frame.page.request.title = cond->indexName;
  frame.page.title = cond->indexName;
  frame.page.request.page = 1;
  frame.selection = 0;
  frame.pgcPopOnFilterCancel = false;
  frame.pgcFilter.open = false;
  browseRefresh();
}

void App::openPgcFilterShortcut() {
  if (busy() || !hasBrowse())
    return;
  const auto &src = browseState();
  std::string initialUrl;
  if (src.pgcModule < src.page.pgcModules.size()) {
    const auto &mod = src.page.pgcModules[src.pgcModule];
    if (!mod.url.empty() && mod.moduleId != 1741 && mod.moduleId != 1745)
      initialUrl = mod.url;
  }
  if (initialUrl.empty()) {
    initialUrl = src.page.request.kind == BrowseKind::Cinema
                     ? "type=2&index_type=2&order=8"
                     : "type=2&index_type=1&order=8";
  }
  const auto query = parsePgcIndexUrl(initialUrl);
  const std::string indexType = query.at("index_type");
  BrowseRoute route;
  route.page.request = {BrowseKind::PgcIndex, {}, serializePgcIndexParams(query),
                        {}, pgcIndexTypeName(indexType)};
  route.page.title = route.page.request.title;
  route.pgcPopOnFilterCancel = true;
  pushBrowse(std::move(route));
  pgcFilterOpenOverlay();
}
#endif

// ---- Comment lists ---------------------------------------------------------------------------
// Video comments and reply threads: up/down move between comments, confirm expands the selected
// one in place, the menu is a card over the list, and left/right are quick like / reply list.
CommentUi *App::commentUi() {
  if (screen() == Screen::Comments)
    return &commentsState().ui;
  if (hasBrowse()) {
    const auto kind = browseState().page.request.kind;
    if (kind == BrowseKind::Comments || kind == BrowseKind::Replies)
      return &browseState().ui;
  }
  return nullptr;
}
const CommentUi *App::commentUi() const {
  return const_cast<App *>(this)->commentUi();
}
bool App::commentPage() const { return commentUi() != nullptr; }
uint32_t App::commentContentVersion() const {
  if (screen() == Screen::Comments)
    return commentsState().contentVersion;
  if (hasBrowse())
    return browseState().contentVersion;
  return 0;
}
int App::commentSelectedRow() const {
  if (screen() == Screen::Comments)
    return static_cast<int>(commentsState().selected);
  return static_cast<int>(browseState().selection);
}
bool App::commentExpanded() const {
  const auto *ui = commentUi();
  return ui && ui->expanded;
}
bool App::commentCanOpenReplies() const {
  if (!commentPage())
    return false;
  const bool thread = hasBrowse() && browseState().page.request.kind == BrowseKind::Replies;
  if (thread)
    return false;
  CommunityComment c;
  BrowseItem item;
  return selectedCommentData(c, item) && c.replies > 0;
}
int App::commentInner() const {
  const auto *ui = commentUi();
  return ui ? ui->inner : 0;
}
void App::commentSetInner(int line) {
  if (auto *ui = commentUi())
    ui->inner = std::max(0, line);
}
bool App::commentMenuOpen() const {
  const auto *ui = commentUi();
  return ui && ui->menuOpen;
}
int App::commentMenuIndex() const {
  const auto *ui = commentUi();
  return ui ? ui->menuIndex : 0;
}
bool App::selectedCommentData(CommunityComment &comment, BrowseItem &item) const {
  if (screen() == Screen::Comments) {
    const auto &items = commentsState().items;
    if (items.empty())
      return false;
    const auto &c = items[std::min(commentsState().selected, items.size() - 1)];
    comment = {std::to_string(c.id), c.root, c.parent, c.mid, c.author,
               c.message, c.like, c.replies, c.action};
    item = {};
    item.comment = comment;
    item.next = {BrowseKind::CommentActions, std::to_string(c.id),
                 std::to_string(detailState().detail.card.aid), {}, "评论操作"};
    return true;
  }
  if (!commentUi())
    return false;
  const auto &frame = browseState();
  if (frame.selection >= frame.page.items.size() ||
      frame.page.items[frame.selection].comment.id.empty())
    return false;
  item = frame.page.items[frame.selection];
  comment = item.comment;
  return true;
}
std::vector<App::CommentTile> App::commentMenuTiles() const {
  std::vector<CommentTile> tiles = {CommentTile::Reply, CommentTile::Like};
  CommunityComment c;
  BrowseItem item;
  const bool thread = hasBrowse() && browseState().page.request.kind == BrowseKind::Replies;
  if (selectedCommentData(c, item) && c.replies > 0 && !thread)
    tiles.push_back(CommentTile::Replies);
  tiles.push_back(CommentTile::More);
  return tiles;
}
void App::commentMoveSelection(int dy) {
  auto *ui = commentUi();
  if (!ui)
    return;
  if (screen() == Screen::Comments) {
    auto &state = commentsState();
    if (state.items.empty())
      return;
    if (dy < 0 && state.selected == 0 && state.window.canStepBack()) {
      if (!busy() && !navigation_.current().error)
        loadPrevComments();
      return;
    }
    *ui = {};
    const int last = static_cast<int>(state.items.size()) - 1;
    const int value = std::max(0, std::min(last, static_cast<int>(state.selected) + dy));
    state.selected = static_cast<size_t>(value);
    // Reaching the last comment fetches the next page, so there is no separate button for it.
    if (dy > 0 && value == last)
      loadMoreComments();
  } else {
    *ui = {};
    browseMove(0, dy);
  }
}
void App::commentConfirm() {
  auto *ui = commentUi();
  if (!ui || busy())
    return;
  CommunityComment c;
  BrowseItem item;
  if (!selectedCommentData(c, item))
    return;
  if (!ui->expanded) {
    ui->expanded = true;
    ui->inner = 0;
    return;
  }
  const bool thread = hasBrowse() && browseState().page.request.kind == BrowseKind::Replies;
  if (!thread && c.replies > 0) {
    commentOpenReplies(c, item.next);
    return;
  }
  ui->expanded = false;
  ui->inner = 0;
}
void App::commentCollapse() {
  if (auto *ui = commentUi()) {
    ui->expanded = false;
    ui->inner = 0;
  }
}
void App::commentOpenMenu() {
  auto *ui = commentUi();
  CommunityComment c;
  BrowseItem item;
  if (!ui || busy() || !selectedCommentData(c, item))
    return;
  ui->menuOpen = true;
  ui->menuIndex = 0;
}
void App::commentMenuMove(int dx) {
  auto *ui = commentUi();
  if (!ui || !ui->menuOpen)
    return;
  const int count = static_cast<int>(commentMenuTiles().size());
  ui->menuIndex = std::max(0, std::min(count - 1, ui->menuIndex + dx));
}
void App::commentMenuClose() {
  if (auto *ui = commentUi())
    ui->menuOpen = false;
}
void App::commentReply(const CommunityComment &c, const BrowseRequest &request) {
  inputWrite_ = {};
  inputWrite_.action = CommunityAction::AddComment;
  inputWrite_.oid = request.aux;
  inputWrite_.type = request.type;
  inputWrite_.parent = c.id;
  inputWrite_.root = c.root.empty() || c.root == "0" ? c.id : c.root;
  if (!sessions_.current().valid()) {
    communityLoginPending_ = true;
    openLogin();
    return;
  }
  communityInputPending_ = true;
}
void App::commentVote(const CommunityComment &c, const BrowseRequest &request) {
  CommunityWrite w;
  w.action = CommunityAction::LikeComment;
  w.oid = request.aux;
  w.id = c.id;
  w.type = request.type;
  w.undo = c.action == 1;
  communityWrite(w);
}
void App::commentOpenReplies(const CommunityComment &c, const BrowseRequest &request) {
  auto r = BrowseRequest{BrowseKind::Replies, request.aux,
                         c.root.empty() || c.root == "0" ? c.id : c.root, {}, "评论回复"};
  r.type = request.type;
  openBrowse(r);
}
void App::commentMenuActivate() {
  auto *ui = commentUi();
  if (!ui || !ui->menuOpen || busy())
    return;
  const auto tiles = commentMenuTiles();
  CommunityComment c;
  BrowseItem item;
  if (!selectedCommentData(c, item) || tiles.empty())
    return;
  const auto tile = tiles[static_cast<size_t>(std::min<int>(ui->menuIndex, static_cast<int>(tiles.size()) - 1))];
  ui->menuOpen = false;
  switch (tile) {
  case CommentTile::Reply: commentReply(c, item.next); break;
  case CommentTile::Like: commentVote(c, item.next); break;
  case CommentTile::Replies: commentOpenReplies(c, item.next); break;
  case CommentTile::More: pushCommentActions(item); break;
  }
}

#ifdef BILI_UI_FIXTURE
// Diagnostic build only (-DBILI_UI_FIXTURE=ON): start on a comment page filled with sample data so
// the layouts can be captured in the emulator without an account or network. The file
// ui-fixture.txt in the package directory selects "comments" or "replies".
void App::loadUiFixture() {
  char mode[16]{};
  if (FILE *file = std::fopen("ui-fixture.txt", "rb")) {
    std::fread(mode, 1, sizeof(mode) - 1, file);
    std::fclose(file);
  }
  const bool replies = std::string(mode).rfind("replies", 0) == 0;
  if (!replies && std::string(mode).rfind("comments", 0) != 0)
    return;
  DetailRoute detail;
  detail.loaded = true;
  detail.detail.card.bvid = "BV1fixture00";
  detail.detail.card.aid = 1001;
  detail.detail.card.title = "Building a Bilibili client for 32 MB of RAM";
  detail.detail.card.author = "TinyCircuits Lab";
  navigation_.push(std::move(detail));
  struct Sample { const char *author, *time, *text; int like, replies; };
  static const Sample samples[] = {
      {"像素老炮", "2小时前", "这个 PSP 播放器真的做出来了，480×272 的小屏幕上还能放弹幕，当年想都不敢想。", 12034, 3},
      {"Synth_Lin", "5小时前", "看了三遍。网络、界面渲染、解码全部跑在掌机上，不是串流，这一点最厉害。作者能不能再讲讲 Media Engine 的缓存一致性问题，那一段我没完全看懂，特别是 DMA 和 VFPU 状态怎么处理。", 3481, 12},
      {"小林同学", "昨天", "磁贴界面太好看了，一下回到 Windows Phone 的年代。", 864, 0},
      {"Retro_Bench", "昨天", "3000 上很流畅。", 207, 1},
      {"掌机考古学家", "2天前", "第一次在 PSP 上看到这么顺的列表滚动，焦点环的滑动很舒服，希望以后能支持自定义强调色。", 95, 0},
      {"Dot_Painter", "3天前", "封面加载速度不错，缓存策略有写文档吗？", 41, 2},
  };
  if (replies) {
    BrowseRoute thread;
    thread.page.request = BrowseRequest{BrowseKind::Replies, "1001", "5001", {}, "评论回复"};
    thread.page.title = "评论回复";
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
      BrowseItem item;
      item.title = samples[i].author;
      item.text = samples[i].text;
      item.next = {BrowseKind::CommentActions, std::to_string(7000 + i), "1001", {}, "评论操作"};
      item.comment = {std::to_string(7000 + i), "5001", "5001", "1", samples[i].author, samples[i].text,
                      samples[i].like, 0, 0};
      thread.page.items.push_back(std::move(item));
    }
    thread.page.hasMore = true;
    pushBrowse(std::move(thread));
    return;
  }
  CommentsRoute list;
  list.end = false;
  list.next = 2;
  for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
    CommentItem item;
    item.id = 5000 + i;
    item.author = samples[i].author;
    item.time = samples[i].time;
    item.message = samples[i].text;
    item.like = samples[i].like;
    item.replies = samples[i].replies;
    item.top = i == 0;
    item.uploader = i == 1;
    item.mid = std::to_string(100 + i);
    item.root = "0";
    item.parent = "0";
    if (i == 1) {
      item.preview.push_back({"掌机考古学家", "Media Engine 的部分在文档里写了，缓存刷新是关键。"});
      item.preview.push_back({"像素老炮", "同问，求作者展开讲讲。"});
    }
    list.items.push_back(std::move(item));
  }
  list.selected = 1;
  navigation_.push(std::move(list));
}
#endif

} // namespace pspapp
