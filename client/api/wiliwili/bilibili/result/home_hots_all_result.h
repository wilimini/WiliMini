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
    bool charging_exclusive = false;
};
inline void from_json(const nlohmann::json& nlohmann_json_j, HotsAllVideoResult& nlohmann_json_t) {
    if (auto it = nlohmann_json_j.find("is_upower_exclusive"); it != nlohmann_json_j.end() && it->is_boolean())
        nlohmann_json_t.charging_exclusive |= it->get<bool>();
    if (auto it = nlohmann_json_j.find("is_charging_arc"); it != nlohmann_json_j.end() && it->is_boolean())
        nlohmann_json_t.charging_exclusive |= it->get<bool>();
    if (auto it = nlohmann_json_j.find("rcmd_reason"); it != nlohmann_json_j.end() && it->is_object()) {
        if (auto c = it->find("content"); c != it->end() && c->is_string() && c->get<std::string>() == "充电专属")
            nlohmann_json_t.charging_exclusive = true;
    }
    NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, aid, bvid, cid, pic, title, duration, pubdate, owner, stat));
}

typedef std::vector<HotsAllVideoResult> HotsAllVideoListResult;

class HotsAllVideoListResultWrapper {
public:
    HotsAllVideoListResult list;
    bool no_more = false;
};
inline void from_json(const nlohmann::json& nlohmann_json_j, HotsAllVideoListResultWrapper& nlohmann_json_t) {
    NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, list, no_more));
}

};  // namespace bilibili