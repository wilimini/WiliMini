#include "../client/bilibili.h"
#include "../client/services/community_service.hpp"
#include "../client/services/pgc_index.hpp"
#include <cassert>
#include <cstdlib>
#include <string>
#include <vector>

/* Stub C symbols normally provided by bilibili.c / app_error.cpp for host tests. */
extern "C" {
volatile int transfer_cancel = 0;
int client_storage_index = 2;
int network_init(void) { return 0; }
int network_connect(void) { return 0; }
int network_ready(void) { return 1; }
int bili_http_credential_host(const char *) { return 1; }
int bili_http_get_response_spill(const char *, BiliHttpResponse *, size_t, size_t, volatile int *) { return -1; }
int bili_http_post_response(const char *, const char *, BiliHttpResponse *, size_t) { return -1; }
void bili_http_free(void *p) { std::free(p); }
}

namespace pspapp {
std::string errorMessage(const AppError &) { return "error"; }
bool mayRetry(const AppError &) { return false; }
} // namespace pspapp

int main() {
    using namespace pspapp;

    /* 1. URL parsing, normalization, and round-trip serialization. */
    {
        auto q = parsePgcIndexUrl(
            "/page/home/bangumi/more?type=2&index_type=1&order=3&area=2&season_month=-1");
        assert(q["type"] == "2");
        assert(q["index_type"] == "1");
        assert(q["order"] == "3");
        assert(q["area"] == "2");
        assert(q["season_month"] == "-1");

        /* Default order for index_type=1 is "8"; for index_type=102 is "2". */
        auto qDefault = parsePgcIndexUrl("/page/home/pgc/more?type=2&index_type=2");
        assert(qDefault["index_type"] == "2");
        assert(qDefault["order"] == "8");

        auto qAll = parsePgcIndexUrl("type=2&index_type=102");
        assert(qAll["index_type"] == "102");
        assert(qAll["order"] == "2");

        /* Encoded values with brackets, commas, colons, spaces survive round-trip. */
        PgcQueryParams rich = {
            {"type", "2"},
            {"index_type", "2"},
            {"order", "4"},
            {"area", "6,7"},
            {"release_date", "[2025-01-01 00:00:00,2026-01-01 00:00:00]"},
        };
        const std::string encoded = serializePgcIndexParams(rich);
        const auto decoded = parsePgcIndexUrl(encoded);
        assert(decoded == rich);

        const auto apiParams = buildPgcIndexApiParams(rich, 3);
        bool foundPage = false, foundDate = false;
        for (const auto &[k, v] : apiParams) {
            if (k == "page") { assert(v == "3"); foundPage = true; }
            if (k == "release_date") {
                assert(v == "[2025-01-01 00:00:00,2026-01-01 00:00:00]");
                foundDate = true;
            }
        }
        assert(foundPage && foundDate);
    }

    /* 2. Condition parsing, query <-> selection mapping, and active chip labels. */
    {
        const nlohmann::json condJson = {
            {"order", {
                {{"field", "8"}, {"name", "综合排序"}},
                {{"field", "3"}, {"name", "最多追番"}},
                {{"field", "4"}, {"name", "最高评分"}},
            }},
            {"filter", {
                {{"field", "area"}, {"name", "地区"}, {"values", {
                    {{"keyword", "-1"}, {"name", "全部地区"}},
                    {{"keyword", "1,6,7"}, {"name", "国产"}},
                    {{"keyword", "2"}, {"name", "日本"}},
                }}},
                {{"field", "year"}, {"name", "年份"}, {"values", {
                    {{"keyword", "-1"}, {"name", "全部年份"}},
                    {{"keyword", "[2026,2027)"}, {"name", "2026"}},
                }}},
            }},
        };

        const auto cond = parsePgcIndexCondition(condJson, "1");
        assert(cond.indexType == "1");
        assert(cond.indexName == "追番");
        assert(cond.filters.size() == 3);
        assert(cond.filters[0].field == "order");
        assert(cond.filters[0].name == "排序");
        assert(cond.filters[1].field == "area");
        assert(cond.filters[2].field == "year");

        /* Default selections produce only the category name chip. */
        const auto defaultQuery = parsePgcIndexUrl("type=2&index_type=1");
        const auto defaultSels = pgcSelectionsFromQuery(defaultQuery, cond);
        assert((defaultSels == std::vector<size_t>{0, 0, 0}));
        const auto defaultLabels = pgcActiveFilterLabels(defaultQuery, &cond);
        assert((defaultLabels == std::vector<std::string>{"追番"}));

        /* Non-default selections appear in display order. */
        const auto customQuery = pgcQueryFromSelections(cond, {1, 2, 1});
        assert(customQuery.at("type") == "2");
        assert(customQuery.at("index_type") == "1");
        assert(customQuery.at("order") == "3");
        assert(customQuery.at("area") == "2");
        assert(customQuery.at("year") == "[2026,2027)");

        const auto labels = pgcActiveFilterLabels(customQuery, &cond);
        assert((labels == std::vector<std::string>{"追番", "最多追番", "日本", "2026"}));

        const auto roundTripSels = pgcSelectionsFromQuery(customQuery, cond);
        assert((roundTripSels == std::vector<size_t>{1, 2, 1}));
    }

    /* 3. CommunityService::load for Bangumi (modules + is_refresh=0/1 + 查看全部 link). */
    {
        std::vector<std::string> urls;
        HttpClient http([&](const std::string &url, ErrorOperation) {
            urls.push_back(url);
            HttpResponse resp;
            if (url.find("is_refresh=0") != std::string::npos) {
                resp.body = R"({
                  "code": 0,
                  "data": {
                    "has_next": 1,
                    "next_cursor": "cursor_1",
                    "modules": [
                      {
                        "module_id": 1741, "title": "我的追番", "style": "follow",
                        "headers": [{"title": "我的追番", "url": "/page/mine/favorite"}],
                        "items": []
                      },
                      {
                        "module_id": 1742, "title": "番剧推荐", "style": "v_card",
                        "headers": [{"title": "查看全部", "url": "/page/home/bangumi/more?type=2&index_type=1&order=3&area=2"}],
                        "items": [
                          {"season_id": 1001, "title": "测试番剧A", "cover": "http://example.com/a.jpg", "bottom_right_badge": {"text": "全12话"}}
                        ]
                      },
                      {
                        "module_id": 1744, "title": "猜你喜欢", "style": "double_feed",
                        "headers": [],
                        "items": [
                          {"season_id": 1002, "title": "测试番剧B", "cover": "http://example.com/b.jpg", "desc": "推荐"}
                        ]
                      }
                    ]
                  }
                })";
            } else {
                resp.body = R"({
                  "code": 0,
                  "data": {
                    "has_next": 0,
                    "next_cursor": "",
                    "modules": [
                      {
                        "module_id": 1744, "title": "猜你喜欢", "style": "double_feed",
                        "headers": [],
                        "items": [
                          {"season_id": 1003, "title": "测试番剧C", "cover": "http://example.com/c.jpg", "desc": "推荐2"}
                        ]
                      }
                    ]
                  }
                })";
            }
            return resp;
        });
        BilibiliApi api(http);
        CommunityService service(api);

        auto initial = service.load({BrowseKind::Bangumi}, Session{});
        assert(initial);
        assert(urls.back().find("is_refresh=0") != std::string::npos);
        assert(urls.back().find("cursor=0") != std::string::npos);
        /* Empty module 1741 skipped; 2 non-empty modules kept. */
        assert(initial.value.pgcModules.size() == 2);
        assert(initial.value.pgcModules[0].title == "番剧推荐");
        assert(initial.value.pgcModules[0].items.size() == 2); /* 1 season + trailing 查看全部 */
        assert(initial.value.pgcModules[0].items[0].subtitle == "全12话");
        assert(initial.value.pgcModules[0].items[1].next.kind == BrowseKind::PgcIndex);
        const auto moreParams = parsePgcIndexUrl(initial.value.pgcModules[0].items[1].next.aux);
        assert(moreParams.at("order") == "3");
        assert(moreParams.at("area") == "2");
        assert(!initial.value.hasMore); /* v_card module does not paginate */
        assert(initial.value.pgcHasMore);
        assert(initial.value.nextCursor == "cursor_1");

        /* Pagination requests is_refresh=1 with next_cursor. */
        auto next = service.load({BrowseKind::Bangumi, {}, {}, "cursor_1", {}, 2}, Session{});
        assert(next);
        assert(urls.back().find("is_refresh=1") != std::string::npos);
        assert(urls.back().find("cursor=cursor_1") != std::string::npos);
        assert(next.value.items.size() == 1);
        assert(next.value.items[0].next.id == "1003");
        assert(!next.value.hasMore);
    }

    /* 4. CommunityService::loadPgcCondition and BrowseKind::PgcIndex. */
    {
        std::string lastUrl;
        HttpClient http([&](const std::string &url, ErrorOperation) {
            lastUrl = url;
            HttpResponse resp;
            if (url.find("/pgc/page/index/condition") != std::string::npos) {
                resp.body = R"({
                  "code": 0,
                  "data": {
                    "order": [{"field": "8", "name": "综合排序"}, {"field": "4", "name": "最高评分"}],
                    "filter": [{"field": "area", "name": "地区", "values": [{"keyword": "-1", "name": "全部地区"}, {"keyword": "2", "name": "日本"}]}]
                  }
                })";
            } else {
                resp.body = R"({
                  "code": 0,
                  "data": {
                    "has_next": 1,
                    "num": 1,
                    "size": 25,
                    "total": 420,
                    "list": [
                      {"season_id": 28747, "title": "凡人修仙传", "cover": "https://example.com/1.jpg", "index_show": "更新至第202话", "order": "9.8分"}
                    ]
                  }
                })";
            }
            return resp;
        });
        BilibiliApi api(http);
        CommunityService service(api);

        auto cond = service.loadPgcCondition("1");
        assert(cond);
        assert(lastUrl.find("/pgc/page/index/condition") != std::string::npos);
        assert(lastUrl.find("type=2") != std::string::npos);
        assert(lastUrl.find("index_type=1") != std::string::npos);
        assert(cond.value.filters.size() == 2);

        auto idx = service.load({BrowseKind::PgcIndex, {}, "type=2&index_type=1&order=4&area=2", {}, {}, 1}, Session{});
        assert(idx);
        assert(lastUrl.find("/pgc/page/index/result") != std::string::npos);
        assert(lastUrl.find("order=4") != std::string::npos);
        assert(lastUrl.find("area=2") != std::string::npos);
        assert(lastUrl.find("page=1") != std::string::npos);
        assert(idx.value.totalCount == 420);
        assert(idx.value.hasMore);
        assert(idx.value.items.size() == 1);
        assert(idx.value.items[0].title == "凡人修仙传");
        assert(idx.value.items[0].subtitle == "9.8分 · 更新至第202话");
        assert(idx.value.items[0].next.kind == BrowseKind::Season);
        assert(idx.value.items[0].next.id == "28747");
    }

    return 0;
}
