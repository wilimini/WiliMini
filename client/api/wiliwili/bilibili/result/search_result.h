//
// Created by fang on 2022/8/2.
//

#pragma once

#include "bilibili/util/json.hpp"
#include <pystring.h>

namespace bilibili {

class VideoSearchBadgeResult {
public:
    std::string text;
    std::string text_color;
    std::string text_color_night;
    std::string bg_color;
    std::string bg_color_night;
    std::string border_color;
    std::string border_color_night;
    int bg_style;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(VideoSearchBadgeResult, text, bg_color);

typedef std::vector<VideoSearchBadgeResult> VideoSearchBadgeListResult;

class MediaScore {
public:
    float score = 0.0f;
    int user_count = 0;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MediaScore, score, user_count);

class VideoItemSearchResult {
public:
    // 搜索的类型：video/media_bangumi/media_ft 视频/影视/番剧
    std::string type;

    uint64_t aid = 0;
    std::string bvid;
    uint64_t season_id = 0;

    std::string title;  // 部分带xml标识关键词
    std::string subtitle;
    std::string areas;             // PGC 作品国家
    std::string season_type_name;  // eg: 番剧
    std::string styles;            // eg: 奇幻/校园
    std::string desc;
    std::string index_show;  // eg:  全12话
    std::string cv;          // 演员
    std::string staff;       //导演
    MediaScore media_score;

    std::string cover;  // 封面

    unsigned int play = 0;     // 播放量
    unsigned int danmaku = 0;  // 弹幕数量
    unsigned int like = 0;     //点赞量

    unsigned int pubdate = 0;  // 发布日期

    std::string rightBottomBadge;

    VideoSearchBadgeResult badge;

    bool charging_exclusive = false;
    bool notSupported{};
};

inline void from_json(const nlohmann::json &nlohmann_json_j, VideoItemSearchResult &nlohmann_json_t) {
    auto video_type = nlohmann_json_j.value("type", std::string{});
    nlohmann_json_t.type = video_type;
    if (video_type == "video") {
        nlohmann_json_j.at("aid").get_to(nlohmann_json_t.aid);
        nlohmann_json_j.at("bvid").get_to(nlohmann_json_t.bvid);
        nlohmann_json_j.at("author").get_to(nlohmann_json_t.subtitle);
        nlohmann_json_j.at("duration").get_to(nlohmann_json_t.rightBottomBadge);
        nlohmann_json_j.at("pic").get_to(nlohmann_json_t.cover);
        nlohmann_json_j.at("play").get_to(nlohmann_json_t.play);
        nlohmann_json_j.at("danmaku").get_to(nlohmann_json_t.danmaku);
        nlohmann_json_j.at("like").get_to(nlohmann_json_t.like);
        nlohmann_json_j.at("pubdate").get_to(nlohmann_json_t.pubdate);
        if (pystring::startswith(nlohmann_json_t.cover, "//")) {
            nlohmann_json_t.cover = "http:" + nlohmann_json_t.cover;
        }
        if (auto it = nlohmann_json_j.find("is_charge_video"); it != nlohmann_json_j.end() && it->is_number_integer())
            nlohmann_json_t.charging_exclusive |= (it->get<int>() != 0);
        if (auto it = nlohmann_json_j.find("is_upower_exclusive"); it != nlohmann_json_j.end() && it->is_boolean())
            nlohmann_json_t.charging_exclusive |= it->get<bool>();
        if (auto it = nlohmann_json_j.find("is_charging_arc"); it != nlohmann_json_j.end() && it->is_boolean())
            nlohmann_json_t.charging_exclusive |= it->get<bool>();
    } else if (video_type == "ketang") {
        // 移除课堂内容，暂不支持播放，可能造成解析错误
        // TODO: 更新到新的搜索接口可以自动过滤掉非video类型的结果
        nlohmann_json_t.notSupported = true;
    } else if (video_type == "media_bangumi" || video_type == "media_ft") {
        // media_bangumi: 番剧
        // media_ft: 影视
        auto optStr = [&](const char *key) -> std::string {
            auto it = nlohmann_json_j.find(key);
            if (it == nlohmann_json_j.end() || !it->is_string()) return {};
            return it->get<std::string>();
        };
        if (auto it = nlohmann_json_j.find("season_id"); it != nlohmann_json_j.end() && it->is_number_unsigned())
            nlohmann_json_t.season_id = it->get<uint64_t>();
        if (auto it = nlohmann_json_j.find("pubtime"); it != nlohmann_json_j.end() && it->is_number_unsigned())
            nlohmann_json_t.pubdate = it->get<unsigned int>();
        nlohmann_json_t.cover = optStr("cover");
        if (pystring::startswith(nlohmann_json_t.cover, "//")) {
            nlohmann_json_t.cover = "https:" + nlohmann_json_t.cover;
        }
        nlohmann_json_t.index_show = optStr("index_show");
        if (auto it = nlohmann_json_j.find("media_score"); it != nlohmann_json_j.end() && it->is_object()) {
            if (auto s = it->find("score"); s != it->end() && s->is_number())
                nlohmann_json_t.media_score.score = s->get<float>();
            if (auto u = it->find("user_count"); u != it->end() && u->is_number_integer())
                nlohmann_json_t.media_score.user_count = u->get<int>();
        }
        nlohmann_json_t.styles = optStr("styles");
        nlohmann_json_t.areas = optStr("areas");
        nlohmann_json_t.desc = optStr("desc");
        nlohmann_json_t.cv    = pystring::replace(optStr("cv"), "\n", " ");
        nlohmann_json_t.staff = pystring::replace(optStr("staff"), "\n", " ");
        nlohmann_json_t.season_type_name = optStr("season_type_name");

        if (nlohmann_json_j.contains("badges") && nlohmann_json_j.at("badges").is_array() &&
            !nlohmann_json_j.at("badges").empty() && nlohmann_json_j.at("badges")[0].is_object()) {
            const auto &b = nlohmann_json_j.at("badges")[0];
            if (auto t = b.find("text"); t != b.end() && t->is_string()) nlohmann_json_t.badge.text = t->get<std::string>();
            if (auto bg = b.find("bg_color"); bg != b.end() && bg->is_string()) nlohmann_json_t.badge.bg_color = bg->get<std::string>();
        }
    }

    if (auto it = nlohmann_json_j.find("title"); it != nlohmann_json_j.end() && it->is_string())
        nlohmann_json_t.title = it->get<std::string>();
}

typedef std::vector<VideoItemSearchResult> VideoItemSearchListResult;

class SearchResult {
public:
    unsigned int page;
    unsigned int pagesize;
    unsigned int numResults;
    unsigned int numPages;
    VideoItemSearchListResult result;
};

inline void from_json(const nlohmann::json &nlohmann_json_j, SearchResult &nlohmann_json_t) {
    if (nlohmann_json_j.contains("result")) {
        nlohmann_json_j.at("result").get_to(nlohmann_json_t.result);
    }
    NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, page, pagesize, numResults, numPages));
}

class SearchHotsResult {
public:
    std::string keyword;
    std::string show_name;
    std::string icon;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SearchHotsResult, keyword, show_name, icon);

typedef std::vector<SearchHotsResult> SearchHotsListResult;

class SearchHotsResultWrapper {
public:
    SearchHotsListResult list;
};

inline void from_json(const nlohmann::json &nlohmann_json_j, SearchHotsResultWrapper &nlohmann_json_t) {
    if (nlohmann_json_j.contains("trending")) {
        nlohmann_json_j.at("trending").at("list").get_to(nlohmann_json_t.list);
    }
}

class SearchSuggest {
public:
    std::string value;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SearchSuggest, value);

class SearchSuggestList {
public:
    std::vector<SearchSuggest> tag;
};
inline void from_json(const nlohmann::json &nlohmann_json_j, SearchSuggestList &nlohmann_json_t) {
    if (nlohmann_json_j.contains("tag") && nlohmann_json_j.at("tag").is_array()) {
        nlohmann_json_j.at("tag").get_to(nlohmann_json_t.tag);
    }
}
}  // namespace bilibili