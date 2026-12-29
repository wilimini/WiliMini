//
// Created by fang on 2022/7/6.
//

#pragma once

#include "bilibili/util/json.hpp"
#include "user_result.h"
#include "home_result.h"

namespace bilibili {

class HotsAllVideoResult {
public:
    uint64_t aid;
    std::string bvid;
    uint64_t cid;
    std::string pic;
    std::string title;
    int duration;
    int pubdate;
    UserSimpleResult owner;
    VideoSimpleStateResult stat;
    RecommendReasonResult rcmd_reason;
};
inline void from_json(const nlohmann::json& nlohmann_json_j, HotsAllVideoResult& nlohmann_json_t) {
    if (nlohmann_json_j.contains("rcmd_reason") && !nlohmann_json_j.at("rcmd_reason").is_null()) {
        nlohmann_json_j.at("rcmd_reason").get_to(nlohmann_json_t.rcmd_reason);
    }
    NLOHMANN_JSON_EXPAND(
        NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, aid, bvid, cid, pic, title, duration, pubdate, owner, stat));
}
inline void to_json(nlohmann::json& nlohmann_json_j, const HotsAllVideoResult& nlohmann_json_t) {
    NLOHMANN_JSON_EXPAND(
        NLOHMANN_JSON_PASTE(NLOHMANN_JSON_TO, aid, bvid, cid, pic, title, duration, pubdate, owner, stat));
}

typedef std::vector<HotsAllVideoResult> HotsAllVideoListResult;

class HotsAllVideoListResultWrapper {
public:
    HotsAllVideoListResult list;
    bool no_more;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(HotsAllVideoListResultWrapper, list, no_more);

};  // namespace bilibili