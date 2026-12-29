#include "stream_json.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>

namespace pspapp {
namespace {

BrowseItem makeLink(BrowseKind kind, const std::string &title, const std::string &id = {}) {
    BrowseItem item;
    item.key = std::to_string(static_cast<int>(kind)) + ":" + id + ":";
    item.title = title;
    item.next = {kind, id, {}, {}, title};
    return item;
}

uint64_t toU64(const std::string &s) {
    char *end = nullptr;
    unsigned long long v = std::strtoull(s.c_str(), &end, 10);
    return !s.empty() && end && *end == '\0' ? static_cast<uint64_t>(v) : 0;
}

int toInt(const std::string &s) {
    char *end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 10);
    return !s.empty() && end && *end == '\0' ? static_cast<int>(v) : 0;
}

class SeasonSax : public nlohmann::json_sax<nlohmann::json> {
  public:
    SeasonSax(uint64_t seasonId, size_t offset, size_t limit, BrowsePage &out, StreamApiMeta &meta)
        : seasonId_(seasonId), offset_(offset), limit_(limit), out_(out), meta_(meta) {}

    void apply() {
        out_.items.clear();
        out_.title = std::move(title_);
        out_.description = std::move(desc_);
        out_.subtitle = std::move(newEpDesc_);
        for (const auto &s : styles_) {
            if (!out_.subtitle.empty()) out_.subtitle += " · ";
            out_.subtitle += s;
        }
        out_.episodeOffset = offset_;
        out_.totalEpisodes = total_;
        if (!out_.description.empty()) {
            auto text = makeLink(BrowseKind::Text, "简介");
            text.text = out_.description;
            out_.items.push_back(std::move(text));
        }
        for (auto &ep : window_) {
            if (hasLastEp_ && lastEpId_ != 0 && ep.epId == lastEpId_) {
                ep.startMs = std::max(0, lastTime_) * 1000LL;
                ep.completed = lastTime_ < 0;
            }
            out_.items.push_back(std::move(ep));
        }
    }

    bool null() override { key_.clear(); return true; }
    bool boolean(bool) override { key_.clear(); return true; }
    bool number_float(number_float_t, const string_t &) override { key_.clear(); return true; }
    bool binary(binary_t &) override { key_.clear(); return true; }

    bool number_integer(number_integer_t v) override {
        onInt(static_cast<int64_t>(v));
        key_.clear();
        return true;
    }

    bool number_unsigned(number_unsigned_t v) override {
        onUint(static_cast<uint64_t>(v));
        key_.clear();
        return true;
    }

    bool string(string_t &v) override {
        if (!skip_ && !stack_.empty()) {
            const C top = stack_.back();
            if (top == C::Result) {
                if (key_ == "title") title_ = v;
                else if (key_ == "evaluate") desc_ = v;
            } else if (top == C::NewEp && key_ == "desc") {
                newEpDesc_ = v;
            } else if (top == C::Styles) {
                styles_.push_back(v);
            } else if (top == C::UserStatus) {
                if (key_ == "last_ep_id") { lastEpId_ = toU64(v); hasLastEp_ = !v.empty(); }
                else if (key_ == "last_time") lastTime_ = toInt(v);
            } else if (top == C::Episode) {
                if (key_ == "title") ep_.title = v;
                else if (key_ == "long_title") ep_.longTitle = v;
                else if (key_ == "bvid") ep_.bvid = v;
                else if (key_ == "cover") ep_.cover = v;
                else if (key_ == "badge") ep_.badge = v;
                else if (key_ == "id") ep_.epId = toU64(v);
                else if (key_ == "aid") ep_.aid = toU64(v);
                else if (key_ == "cid") ep_.cid = toU64(v);
                else if (key_ == "duration") ep_.durationMs = toInt(v);
            }
        }
        key_.clear();
        return true;
    }

    bool key(string_t &v) override {
        if (!skip_ && !stack_.empty()) key_ = v;
        return true;
    }

    bool start_object(std::size_t) override {
        if (skip_) { ++skip_; return true; }
        if (stack_.empty()) { stack_.push_back(C::Root); return true; }
        const C top = stack_.back();
        const std::string k = std::move(key_);
        key_.clear();
        if (top == C::Root && !meta_.hasData && (k == "result" || k == "data")) {
            meta_.hasData = true;
            stack_.push_back(C::Result);
            return true;
        }
        if (top == C::Result && k == "new_ep") { stack_.push_back(C::NewEp); return true; }
        if (top == C::Result && k == "user_status") { stack_.push_back(C::UserStatus); return true; }
        if (top == C::SectionArr) { stack_.push_back(C::SectionObj); return true; }
        if (top == C::Episodes) {
            const size_t ordinal = total_++;
            if (ordinal >= offset_ && ordinal - offset_ < limit_) {
                ep_ = {};
                stack_.push_back(C::Episode);
                return true;
            }
        }
        skip_ = 1;
        return true;
    }

    bool end_object() override {
        if (skip_) { --skip_; return true; }
        if (stack_.empty()) return false;
        const C popped = stack_.back();
        stack_.pop_back();
        key_.clear();
        if (popped == C::Episode) emitEpisode();
        return true;
    }

    bool start_array(std::size_t) override {
        if (skip_) { ++skip_; return true; }
        if (stack_.empty()) return false;
        const C top = stack_.back();
        const std::string k = std::move(key_);
        key_.clear();
        if (top == C::Result && k == "styles") { stack_.push_back(C::Styles); return true; }
        if ((top == C::Result || top == C::SectionObj) && k == "episodes") {
            stack_.push_back(C::Episodes);
            return true;
        }
        if (top == C::Result && k == "section") { stack_.push_back(C::SectionArr); return true; }
        skip_ = 1;
        return true;
    }

    bool end_array() override {
        if (skip_) { --skip_; return true; }
        if (stack_.empty()) return false;
        stack_.pop_back();
        key_.clear();
        return true;
    }

    bool parse_error(std::size_t, const std::string &, const nlohmann::detail::exception &) override {
        return false;
    }

  private:
    enum class C { Root, Result, NewEp, Styles, UserStatus, Episodes, Episode, SectionArr, SectionObj };
    struct Ep {
        uint64_t aid = 0, cid = 0, epId = 0;
        int durationMs = 0;
        std::string title, longTitle, bvid, cover, badge;
    };

    void onInt(int64_t v) {
        if (skip_ || stack_.empty()) return;
        const C top = stack_.back();
        if (top == C::Root && key_ == "code") { meta_.code = static_cast<int>(v); meta_.hasCode = true; }
        else if (top == C::UserStatus && key_ == "last_time") lastTime_ = static_cast<int>(v);
        else if (top == C::UserStatus && key_ == "last_ep_id" && v >= 0) {
            lastEpId_ = static_cast<uint64_t>(v);
            hasLastEp_ = true;
        } else if (top == C::Episode) {
            if (key_ == "id" && v >= 0) ep_.epId = static_cast<uint64_t>(v);
            else if (key_ == "aid" && v >= 0) ep_.aid = static_cast<uint64_t>(v);
            else if (key_ == "cid" && v >= 0) ep_.cid = static_cast<uint64_t>(v);
            else if (key_ == "duration") ep_.durationMs = static_cast<int>(v);
            else if (key_ == "title") ep_.title = std::to_string(v);
        }
    }

    void onUint(uint64_t v) {
        if (skip_ || stack_.empty()) return;
        const C top = stack_.back();
        if (top == C::Root && key_ == "code") { meta_.code = static_cast<int>(v); meta_.hasCode = true; }
        else if (top == C::UserStatus && key_ == "last_time") lastTime_ = static_cast<int>(v);
        else if (top == C::UserStatus && key_ == "last_ep_id") { lastEpId_ = v; hasLastEp_ = true; }
        else if (top == C::Episode) {
            if (key_ == "id") ep_.epId = v;
            else if (key_ == "aid") ep_.aid = v;
            else if (key_ == "cid") ep_.cid = v;
            else if (key_ == "duration") ep_.durationMs = static_cast<int>(v);
            else if (key_ == "title") ep_.title = std::to_string(v);
        }
    }

    void emitEpisode() {
        std::string label = ep_.title;
        if (label.size() == 1 && label[0] >= '0' && label[0] <= '9') label = "0" + label;
        BrowseItem item = makeLink(BrowseKind::Episode, label + " " + ep_.longTitle,
                                   std::to_string(ep_.epId));
        item.bvid = std::move(ep_.bvid);
        item.aid = ep_.aid;
        item.cid = ep_.cid;
        item.epId = ep_.epId;
        item.picture = std::move(ep_.cover);
        item.duration = ep_.durationMs / 1000;
        item.seasonId = seasonId_;
        item.subtitle = std::move(ep_.badge);
        window_.push_back(std::move(item));
    }

    uint64_t seasonId_;
    size_t offset_, limit_, total_ = 0, skip_ = 0;
    BrowsePage &out_;
    StreamApiMeta &meta_;
    std::vector<C> stack_;
    std::string key_, title_, desc_, newEpDesc_;
    std::vector<std::string> styles_;
    uint64_t lastEpId_ = 0;
    int lastTime_ = 0;
    bool hasLastEp_ = false;
    Ep ep_;
    std::vector<BrowseItem> window_;
};

} // namespace

void parseSeasonStream(const HttpResponse &response, uint64_t seasonId,
                       size_t windowOffset, size_t windowSize,
                       BrowsePage &out, StreamApiMeta &meta) {
    meta = {};
    SeasonSax sax(seasonId, windowOffset, windowSize, out, meta);
    if (!response.spilled()) {
        meta.parseOk = nlohmann::json::sax_parse(response.body, &sax);
    } else if (std::FILE *file = std::fopen(response.bodyPath.c_str(), "rb")) {
        char buf[8192];
        std::setvbuf(file, buf, _IOFBF, sizeof(buf));
        try {
            meta.parseOk = nlohmann::json::sax_parse(file, &sax);
        } catch (...) {
            std::fclose(file);
            throw;
        }
        std::fclose(file);
    }
    if (meta.parseOk && meta.hasCode && meta.code == 0 && meta.hasData)
        sax.apply();
}

namespace {

class VideoDetailSax : public nlohmann::json_sax<nlohmann::json> {
  public:
    VideoDetailSax(VideoDetailView &out, StreamApiMeta &meta)
        : out_(out), meta_(meta) {}

    void apply() {
        out_.collection.id = seasonId_;
        out_.collection.title = std::move(seasonTitle_);
        out_.collection.windowOffset = windowOffset_;
        out_.collection.totalCount = std::max(epCount_, static_cast<int>(totalSeen_));
        out_.collection.episodes.assign(
            std::make_move_iterator(episodes_.begin()),
            std::make_move_iterator(episodes_.end()));
        if (sectionCount_ <= 1) {
            for (auto &ep : out_.collection.episodes) ep.section.clear();
        }
        out_.collection.currentIndex = currentIdx_;
        if (out_.collection.currentIndex < 0) {
            for (size_t i = 0; i < out_.collection.episodes.size(); ++i) {
                const auto &ep = out_.collection.episodes[i];
                if ((out_.card.aid && ep.aid == out_.card.aid) ||
                    (!out_.card.bvid.empty() && ep.bvid == out_.card.bvid)) {
                    out_.collection.currentIndex = static_cast<int>(i);
                    break;
                }
            }
        }
    }

    bool null() override { key_.clear(); return true; }
    bool boolean(bool) override { key_.clear(); return true; }
    bool number_float(number_float_t, const string_t &) override { key_.clear(); return true; }
    bool binary(binary_t &) override { key_.clear(); return true; }

    bool number_integer(number_integer_t v) override {
        onInt(static_cast<int64_t>(v));
        key_.clear();
        return true;
    }

    bool number_unsigned(number_unsigned_t v) override {
        onUint(static_cast<uint64_t>(v));
        key_.clear();
        return true;
    }

    bool string(string_t &v) override {
        if (!skip_ && !stack_.empty()) {
            const C top = stack_.back();
            if (top == C::View) {
                if (key_ == "bvid") out_.card.bvid = v;
                else if (key_ == "pic") out_.card.picture = v;
                else if (key_ == "title") out_.card.title = v;
                else if (key_ == "desc") out_.description = v;
            } else if (top == C::Owner) {
                if (key_ == "name") out_.card.author = v;
                else if (key_ == "mid") out_.card.mid = v;
            } else if (top == C::Page) {
                if (key_ == "part") page_.title = v;
            } else if (top == C::Season) {
                if (key_ == "title") seasonTitle_ = v;
            } else if (top == C::Section) {
                if (key_ == "title") sectionTitle_ = v;
            } else if (top == C::Episode) {
                if (key_ == "bvid") ep_.bvid = v;
                else if (key_ == "title") ep_.title = v;
            } else if (top == C::RelItem) {
                if (key_ == "bvid") rel_.bvid = v;
                else if (key_ == "pic") rel_.picture = v;
                else if (key_ == "title") rel_.title = v;
                else if (key_ == "rcmd_reason") rel_.rcmdReason = v;
            } else if (top == C::RelOwner) {
                if (key_ == "name") rel_.author = v;
                else if (key_ == "mid") rel_.mid = v;
            } else if (top == C::RelReason) {
                if (key_ == "content") rel_.rcmdReason = v;
            }
        }
        key_.clear();
        return true;
    }

    bool key(string_t &v) override {
        if (!skip_) key_ = v;
        return true;
    }

    bool start_object(std::size_t) override {
        if (skip_) { ++skip_; return true; }
        std::string k = std::move(key_);
        key_.clear();
        if (stack_.empty()) { stack_.push_back(C::Root); return true; }
        const C top = stack_.back();
        if (top == C::Root && k == "data") { meta_.hasData = true; stack_.push_back(C::View); }
        else if (top == C::View && k == "View") stack_.push_back(C::View);
        else if (top == C::View && k == "owner") stack_.push_back(C::Owner);
        else if (top == C::View && k == "stat") stack_.push_back(C::Stat);
        else if (top == C::View && k == "ugc_season") stack_.push_back(C::Season);
        else if (top == C::Pages) { page_ = {}; stack_.push_back(C::Page); }
        else if (top == C::Sections) { sectionTitle_.clear(); ++sectionCount_; stack_.push_back(C::Section); }
        else if (top == C::Episodes) {
            ep_ = {};
            ep_.section = sectionTitle_;
            epPageCid_ = 0;
            epPageDur_ = 0;
            stack_.push_back(C::Episode);
        } else if (top == C::Episode && k == "page") stack_.push_back(C::EpPage);
        else if (top == C::Related) {
            if (out_.related.size() < kMaxRelatedVideos) {
                rel_ = {};
                stack_.push_back(C::RelItem);
            } else {
                skip_ = 1;
            }
        } else if (top == C::RelItem && k == "owner") stack_.push_back(C::RelOwner);
        else if (top == C::RelItem && k == "stat") stack_.push_back(C::RelStat);
        else if (top == C::RelItem && k == "rcmd_reason") stack_.push_back(C::RelReason);
        else skip_ = 1;
        return true;
    }

    bool end_object() override {
        if (skip_) { --skip_; return true; }
        if (stack_.empty()) return true;
        const C done = stack_.back();
        stack_.pop_back();
        if (done == C::Page) {
            out_.pages.push_back(std::move(page_));
        } else if (done == C::RelItem) {
            if (!rel_.bvid.empty() && !rel_.title.empty() && out_.related.size() < kMaxRelatedVideos)
                out_.related.push_back(std::move(rel_));
        } else if (done == C::Episode) {
            if (ep_.cid == 0) ep_.cid = epPageCid_;
            ep_.duration = epPageDur_;
            const bool isCurrent = (out_.card.aid && ep_.aid == out_.card.aid) ||
                                   (!out_.card.bvid.empty() && ep_.bvid == out_.card.bvid);
            ++totalSeen_;
            if (!foundCurrent_) {
                if (episodes_.size() == kMaxCollectionEpisodes) {
                    episodes_.pop_front();
                    ++windowOffset_;
                }
                if (isCurrent) {
                    foundCurrent_ = true;
                    currentIdx_ = static_cast<int>(episodes_.size());
                }
                episodes_.push_back(std::move(ep_));
            } else if (episodes_.size() < kMaxCollectionEpisodes) {
                episodes_.push_back(std::move(ep_));
            } else if (currentIdx_ > static_cast<int>(kMaxCollectionEpisodes / 2)) {
                episodes_.pop_front();
                ++windowOffset_;
                --currentIdx_;
                episodes_.push_back(std::move(ep_));
            }
        }
        return true;
    }

    bool start_array(std::size_t) override {
        if (skip_) { ++skip_; return true; }
        std::string k = std::move(key_);
        key_.clear();
        if (stack_.empty()) { skip_ = 1; return true; }
        const C top = stack_.back();
        if (top == C::View && k == "pages") stack_.push_back(C::Pages);
        else if (top == C::View && k == "Related") stack_.push_back(C::Related);
        else if (top == C::Season && k == "sections") stack_.push_back(C::Sections);
        else if (top == C::Section && k == "episodes") stack_.push_back(C::Episodes);
        else skip_ = 1;
        return true;
    }

    bool end_array() override {
        if (skip_) { --skip_; return true; }
        if (!stack_.empty()) stack_.pop_back();
        return true;
    }

    bool parse_error(std::size_t, const std::string &, const nlohmann::detail::exception &) override {
        return false;
    }

  private:
    enum class C {
        Root, View, Owner, Stat, Pages, Page, Season, Sections, Section, Episodes, Episode, EpPage,
        Related, RelItem, RelOwner, RelStat, RelReason
    };

    void onInt(int64_t v) {
        if (skip_ || stack_.empty()) return;
        const C top = stack_.back();
        if (top == C::Root && key_ == "code") { meta_.code = static_cast<int>(v); meta_.hasCode = true; }
        else if (top == C::View) {
            if (key_ == "aid" && v >= 0) out_.card.aid = static_cast<uint64_t>(v);
            else if (key_ == "duration" && v >= 0) out_.card.duration = static_cast<int>(v);
            else if (key_ == "pubdate" && v > 0) out_.card.pubdate = v;
        } else if (top == C::Owner) {
            if (key_ == "mid" && v >= 0) out_.card.mid = std::to_string(v);
        } else if (top == C::Stat) {
            const uint64_t u = v > 0 ? static_cast<uint64_t>(v) : 0;
            if (key_ == "view") out_.card.views = u;
            else if (key_ == "danmaku") { out_.danmaku = u; out_.card.danmaku = u; }
            else if (key_ == "like") out_.like = u;
            else if (key_ == "coin") out_.coin = u;
            else if (key_ == "favorite") out_.favorite = u;
        } else if (top == C::Page) {
            if (key_ == "cid" && v >= 0) page_.cid = static_cast<uint64_t>(v);
            else if (key_ == "duration" && v >= 0) page_.duration = static_cast<int>(v);
        } else if (top == C::Season) {
            if (key_ == "id" && v >= 0) seasonId_ = static_cast<uint64_t>(v);
            else if (key_ == "ep_count" && v >= 0) epCount_ = static_cast<int>(v);
        } else if (top == C::Episode) {
            if (key_ == "aid" && v >= 0) ep_.aid = static_cast<uint64_t>(v);
            else if (key_ == "cid" && v >= 0) ep_.cid = static_cast<uint64_t>(v);
        } else if (top == C::EpPage) {
            if (key_ == "cid" && v >= 0) epPageCid_ = static_cast<uint64_t>(v);
            else if (key_ == "duration" && v >= 0) epPageDur_ = static_cast<int>(v);
        } else if (top == C::RelItem) {
            if (key_ == "aid" && v >= 0) rel_.aid = static_cast<uint64_t>(v);
            else if (key_ == "cid" && v >= 0) rel_.cid = static_cast<uint64_t>(v);
            else if (key_ == "duration" && v >= 0) rel_.duration = static_cast<int>(v);
            else if (key_ == "pubdate" && v > 0) rel_.pubdate = v;
        } else if (top == C::RelOwner) {
            if (key_ == "mid" && v >= 0) rel_.mid = std::to_string(v);
        } else if (top == C::RelStat) {
            const uint64_t u = v > 0 ? static_cast<uint64_t>(v) : 0;
            if (key_ == "view") rel_.views = u;
            else if (key_ == "danmaku") rel_.danmaku = u;
        }
    }

    void onUint(uint64_t v) {
        if (skip_ || stack_.empty()) return;
        const C top = stack_.back();
        if (top == C::Root && key_ == "code") { meta_.code = static_cast<int>(v); meta_.hasCode = true; }
        else if (top == C::View) {
            if (key_ == "aid") out_.card.aid = v;
            else if (key_ == "duration") out_.card.duration = static_cast<int>(v);
            else if (key_ == "pubdate") out_.card.pubdate = static_cast<int64_t>(v);
        } else if (top == C::Owner) {
            if (key_ == "mid") out_.card.mid = std::to_string(v);
        } else if (top == C::Stat) {
            if (key_ == "view") out_.card.views = v;
            else if (key_ == "danmaku") { out_.danmaku = v; out_.card.danmaku = v; }
            else if (key_ == "like") out_.like = v;
            else if (key_ == "coin") out_.coin = v;
            else if (key_ == "favorite") out_.favorite = v;
        } else if (top == C::Page) {
            if (key_ == "cid") page_.cid = v;
            else if (key_ == "duration") page_.duration = static_cast<int>(v);
        } else if (top == C::Season) {
            if (key_ == "id") seasonId_ = v;
            else if (key_ == "ep_count") epCount_ = static_cast<int>(v);
        } else if (top == C::Episode) {
            if (key_ == "aid") ep_.aid = v;
            else if (key_ == "cid") ep_.cid = v;
        } else if (top == C::EpPage) {
            if (key_ == "cid") epPageCid_ = v;
            else if (key_ == "duration") epPageDur_ = static_cast<int>(v);
        } else if (top == C::RelItem) {
            if (key_ == "aid") rel_.aid = v;
            else if (key_ == "cid") rel_.cid = v;
            else if (key_ == "duration") rel_.duration = static_cast<int>(v);
            else if (key_ == "pubdate") rel_.pubdate = static_cast<int64_t>(v);
        } else if (top == C::RelOwner) {
            if (key_ == "mid") rel_.mid = std::to_string(v);
        } else if (top == C::RelStat) {
            if (key_ == "view") rel_.views = v;
            else if (key_ == "danmaku") rel_.danmaku = v;
        }
    }

    VideoDetailView &out_;
    StreamApiMeta &meta_;
    std::vector<C> stack_;
    std::string key_, seasonTitle_, sectionTitle_;
    size_t skip_ = 0, windowOffset_ = 0, totalSeen_ = 0;
    uint64_t seasonId_ = 0, epPageCid_ = 0;
    int epCount_ = 0, epPageDur_ = 0, sectionCount_ = 0, currentIdx_ = -1;
    bool foundCurrent_ = false;
    VideoPart page_;
    VideoCollectionEpisode ep_;
    VideoCard rel_;
    std::deque<VideoCollectionEpisode> episodes_;
};

} // namespace

void parseVideoDetailStream(const HttpResponse &response,
                            VideoDetailView &out, StreamApiMeta &meta) {
    meta = {};
    out = {};
    VideoDetailSax sax(out, meta);
    if (!response.spilled()) {
        meta.parseOk = nlohmann::json::sax_parse(response.body, &sax);
    } else if (std::FILE *file = std::fopen(response.bodyPath.c_str(), "rb")) {
        char buf[8192];
        std::setvbuf(file, buf, _IOFBF, sizeof(buf));
        try {
            meta.parseOk = nlohmann::json::sax_parse(file, &sax);
        } catch (...) {
            std::fclose(file);
            throw;
        }
        std::fclose(file);
    }
    if (meta.parseOk && meta.hasCode && meta.code == 0 && meta.hasData)
        sax.apply();
}

} // namespace pspapp
