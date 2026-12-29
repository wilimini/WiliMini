#include "../client/bilibili.h"
#include "../client/services/app_error.hpp"
#include "../client/services/community_service.hpp"
#include <wili_log.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

extern "C" {
volatile int transfer_cancel = 0;
int network_init(void) { return 0; }
int network_connect(void) { return 0; }
int network_ready(void) { return 1; }
int bili_http_credential_host(const char *) { return 1; }
int bili_http_get_response_spill(const char *, BiliHttpResponse *, size_t, size_t, volatile int *) { return -1; }
int bili_http_post_response(const char *, const char *, BiliHttpResponse *, size_t) { return -1; }
void bili_http_free(void *p) { std::free(p); }
unsigned char wili_log_levels[WLC_COUNT] = {};
void wili_log_write(WiliLogChannel, WiliLogLevel, const char *, ...) {}
int wili_log_files(void) { return 0; }
int wili_log_dump(FILE *) { return 0; }
}

using namespace pspapp;

struct RecordedCall {
    std::string method;
    std::string url;
    std::string body;
};

static HttpClient makeMockHttp(std::vector<RecordedCall> &calls,
                               const std::string &watchLaterBody,
                               const std::string &relationBody,
                               const std::string &postBody) {
    auto getFn = [&calls, watchLaterBody, relationBody](const std::string &url, ErrorOperation op) -> HttpResponse {
        calls.push_back({"GET", url, {}});
        HttpResponse resp;
        if (url.find("/x/v2/history/toview/web") != std::string::npos) {
            resp.body = watchLaterBody;
            return resp;
        }
        if (url.find("/x/web-interface/archive/relation") != std::string::npos) {
            resp.body = relationBody;
            return resp;
        }
        resp.error = {ErrorDomain::Network, ErrorKind::HttpFailure, op, 0, 404};
        return resp;
    };
    auto postFn = [&calls, postBody](const std::string &url, const std::string &body, ErrorOperation) -> HttpResponse {
        calls.push_back({"POST", url, body});
        HttpResponse resp;
        resp.body = postBody;
        return resp;
    };
    return HttpClient(getFn, postFn);
}

static Session makeSession() {
    Session s;
    s.mid = "12345";
    s.cookies = "SESSDATA=abc; bili_jct=tok987; DedeUserID=12345";
    return s;
}

static void testVideoActionsLoggedOut() {
    std::vector<RecordedCall> calls;
    HttpClient http = makeMockHttp(calls, "", "", "");
    BilibiliApi api(http);
    CommunityService svc(api);

    Session empty;
    auto res = svc.load({BrowseKind::VideoActions, "170001"}, empty);
    assert(res);
    assert(calls.empty());
    assert(!res.value.videoLiked);
    assert(res.value.videoCoins == 0);
    assert(res.value.items.size() == 8);
    assert(res.value.items[0].next.id == "video-like");
    assert(res.value.items[0].title == "点赞");
    assert(res.value.items[1].next.id == "video-triple");
    assert(res.value.items[2].next.id == "video-coin-1");
    assert(res.value.items[3].next.id == "video-coin-2");
    assert(res.value.items[4].next.kind == BrowseKind::ChooseCollection);
    assert(res.value.items[5].next.id == "local-later");
    assert(res.value.items[6].next.id == "cloud-later");
    assert(res.value.items[7].next.id == "restart");
}

static void testVideoActionsLikedAndOneCoin() {
    std::vector<RecordedCall> calls;
    HttpClient http = makeMockHttp(
        calls,
        R"({"code":0,"data":{"list":[{"aid":170001}]}})",
        R"({"code":0,"data":{"like":true,"coin":1,"favorite":false}})",
        "");
    BilibiliApi api(http);
    CommunityService svc(api);

    auto res = svc.load({BrowseKind::VideoActions, "170001"}, makeSession());
    assert(res);
    assert(calls.size() == 2);
    assert(calls[1].url.find("aid=170001") != std::string::npos);
    assert(res.value.followed);
    assert(res.value.videoLiked);
    assert(res.value.videoCoins == 1);
    assert(res.value.items.size() == 7);
    assert(res.value.items[0].title == "取消点赞");
    assert(res.value.items[0].subtitle == "已点赞");
    assert(res.value.items[1].next.id == "video-triple");
    assert(res.value.items[2].next.id == "video-coin-1");
    assert(res.value.items[2].title == "再投 1 币");
    assert(res.value.items[2].subtitle == "已投 1 币");
}

static void testVideoActionsMaxCoins() {
    std::vector<RecordedCall> calls;
    HttpClient http = makeMockHttp(
        calls,
        R"({"code":0,"data":{"list":[]}})",
        R"({"code":0,"data":{"like":false,"coin":2}})",
        "");
    BilibiliApi api(http);
    CommunityService svc(api);

    auto res = svc.load({BrowseKind::VideoActions, "170001"}, makeSession());
    assert(res);
    assert(!res.value.videoLiked);
    assert(res.value.videoCoins == 2);
    assert(res.value.items[0].title == "点赞");
    assert(res.value.items[1].next.id == "video-triple");
    assert(res.value.items[2].next.id == "video-coin-done");
    assert(res.value.items[2].title == "已投 2 币");
    assert(res.value.items[2].subtitle == "已达投币上限");
}

static void testLikeAndCoinWrites() {
    std::vector<RecordedCall> calls;
    HttpClient http = makeMockHttp(calls, "", "", R"({"code":0,"data":{"like":true}})");
    BilibiliApi api(http);
    CommunityService svc(api);
    const Session s = makeSession();

    // Like
    CommunityWrite likeW;
    likeW.action = CommunityAction::LikeVideo;
    likeW.id = "170001";
    likeW.undo = false;
    assert(svc.write(likeW, s));
    assert(calls.size() == 1);
    assert(calls[0].method == "POST");
    assert(calls[0].url == "https://api.bilibili.com/x/web-interface/archive/like");
    assert(calls[0].body == "csrf=tok987&aid=170001&like=1");

    // Unlike
    likeW.undo = true;
    assert(svc.write(likeW, s));
    assert(calls[1].body == "csrf=tok987&aid=170001&like=2");

    // Triple
    CommunityWrite tripleW;
    tripleW.action = CommunityAction::TripleVideo;
    tripleW.id = "170001";
    assert(svc.write(tripleW, s));
    assert(calls[2].url == "https://api.bilibili.com/x/web-interface/archive/like/triple");
    assert(calls[2].body == "csrf=tok987&aid=170001");

    // Coin x1
    CommunityWrite coinW;
    coinW.action = CommunityAction::CoinVideo;
    coinW.id = "170001";
    coinW.multiply = 1;
    assert(svc.write(coinW, s));
    assert(calls[3].url == "https://api.bilibili.com/x/web-interface/coin/add");
    assert(calls[3].body == "csrf=tok987&aid=170001&multiply=1&select_like=0");

    // Coin x2
    coinW.multiply = 2;
    assert(svc.write(coinW, s));
    assert(calls[4].body == "csrf=tok987&aid=170001&multiply=2&select_like=0");

    // Logged out fails with LoginRequired without making a request.
    Session empty;
    auto err = svc.write(coinW, empty);
    assert(!err);
    assert(err.error.kind == ErrorKind::LoginRequired);
    assert(calls.size() == 5);
}

static void testErrorMessages() {
    auto msg = [](int code) {
        return errorMessage({ErrorDomain::Api, ErrorKind::ApiRejected, ErrorOperation::Request, code});
    };
    assert(msg(-104).find("硬币不足") != std::string::npos);
    assert(msg(34005).find("超过投币上限") != std::string::npos);
    assert(msg(34002).find("无法给该视频投币") != std::string::npos);
    assert(msg(65006).find("已经点过赞了") != std::string::npos);
    assert(msg(65004).find("还未点赞") != std::string::npos);
}

int main() {
    testVideoActionsLoggedOut();
    testVideoActionsLikedAndOneCoin();
    testVideoActionsMaxCoins();
    testLikeAndCoinWrites();
    testErrorMessages();
    std::puts("video_actions_test passed");
    return 0;
}
