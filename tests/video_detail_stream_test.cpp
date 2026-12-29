#include "../client/services/stream_json.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

using namespace pspapp;

namespace {

void testSingleSectionAndArcSkip() {
    HttpResponse resp;
    resp.body = R"({
      "code": 0,
      "data": {
        "bvid": "BV1test0002",
        "aid": 2002,
        "pic": "http://i0.hdslb.com/cover.jpg",
        "title": "Episode Two",
        "desc": "Second video",
        "duration": 180,
        "owner": { "mid": 42, "name": "TestUP" },
        "stat": { "view": 12345, "danmaku": 67, "like": 890, "coin": 12, "favorite": 34 },
        "pages": [
          { "cid": 20021, "page": 1, "part": "Part 1", "duration": 180 }
        ],
        "ugc_season": {
          "id": 9001,
          "title": "My Collection",
          "ep_count": 3,
          "sections": [
            {
              "id": 1,
              "title": "正片",
              "episodes": [
                {
                  "id": 1, "aid": 2001, "cid": 20011, "bvid": "BV1test0001", "title": "Ep 1",
                  "arc": { "title": "IGNORED", "desc": "HUGE_PAYLOAD", "nested": { "a": [1,2,3] } },
                  "page": { "cid": 20011, "duration": 120 }
                },
                {
                  "id": 2, "aid": 2002, "cid": 0, "bvid": "BV1test0002", "title": "Ep 2",
                  "arc": { "pic": "ignored.jpg" },
                  "page": { "cid": 20021, "duration": 180 }
                },
                {
                  "id": 3, "aid": 2003, "cid": 20031, "bvid": "BV1test0003", "title": "Ep 3",
                  "page": { "cid": 20031, "duration": 240 }
                }
              ]
            }
          ]
        }
      }
    })";

    VideoDetailView out;
    StreamApiMeta meta;
    parseVideoDetailStream(resp, out, meta);
    assert(meta.parseOk && meta.hasCode && meta.code == 0 && meta.hasData);
    assert(out.card.bvid == "BV1test0002" && out.card.aid == 2002);
    assert(out.card.author == "TestUP" && out.card.mid == "42");
    assert(out.card.views == 12345 && out.danmaku == 67 && out.like == 890 && out.coin == 12 && out.favorite == 34);
    assert(out.pages.size() == 1 && out.pages[0].cid == 20021 && out.pages[0].duration == 180);
    assert(out.collection.id == 9001 && out.collection.title == "My Collection");
    assert(out.collection.totalCount == 3 && out.collection.windowOffset == 0);
    assert(out.collection.episodes.size() == 3 && out.collection.currentIndex == 1);
    assert(out.collection.episodes[0].section.empty()); // single section omits redundant section label
    assert(out.collection.episodes[1].cid == 20021 && out.collection.episodes[1].duration == 180);
    assert(out.collection.episodes[2].bvid == "BV1test0003" && out.collection.episodes[2].duration == 240);
}

void testMultiSectionAndLargeWindowSpill() {
    const std::string path = "/tmp/wili-detail-stream-test.json";
    {
        std::ofstream f(path, std::ios::binary);
        f << R"({"code":0,"data":{"bvid":"BV1ep0650","aid":1650,"title":"Ep 650","owner":{"mid":7,"name":"BigUP"},"stat":{"view":1},"pages":[{"cid":9650,"part":"P1","duration":60}],"ugc_season":{"id":77,"title":"Huge","ep_count":800,"sections":[{"id":1,"title":"S1","episodes":[)";
        for (int i = 0; i < 400; ++i) {
            if (i) f << ',';
            f << "{\"aid\":" << (1000 + i) << ",\"cid\":" << (9000 + i)
              << ",\"bvid\":\"BV1ep" << (i < 100 ? "00" : "0") << i
              << "\",\"title\":\"E" << i
              << "\",\"arc\":{\"junk\":\"xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\"},\"page\":{\"duration\":" << (60 + i) << "}}";
        }
        f << R"(]},{"id":2,"title":"S2","episodes":[)";
        for (int i = 400; i < 800; ++i) {
            if (i > 400) f << ',';
            f << "{\"aid\":" << (1000 + i) << ",\"cid\":" << (9000 + i)
              << ",\"bvid\":\"BV1ep0" << i
              << "\",\"title\":\"E" << i
              << "\",\"page\":{\"duration\":" << (60 + i) << "}}";
        }
        f << "]}]}}}";
    }

    HttpResponse resp;
    resp.bodyPath = path;
    VideoDetailView out;
    StreamApiMeta meta;
    parseVideoDetailStream(resp, out, meta);
    std::remove(path.c_str());

    assert(meta.parseOk && meta.hasCode && meta.code == 0 && meta.hasData);
    assert(out.collection.totalCount == 800);
    assert(out.collection.episodes.size() == kMaxCollectionEpisodes);
    assert(out.collection.currentIndex >= 0);
    const auto &cur = out.collection.episodes[static_cast<size_t>(out.collection.currentIndex)];
    assert(cur.aid == 1650 && cur.title == "E650" && cur.section == "S2");
    assert(out.collection.windowOffset + static_cast<size_t>(out.collection.currentIndex) == 650);
    // Next episode (651) must be immediately available after currentIndex
    assert(static_cast<size_t>(out.collection.currentIndex + 1) < out.collection.episodes.size());
    assert(out.collection.episodes[static_cast<size_t>(out.collection.currentIndex + 1)].aid == 1651);
}

void testNoCollectionAndErrorCode() {
    HttpResponse resp;
    resp.body = R"({"code":0,"data":{"bvid":"BV1solo","aid":1,"title":"Solo","ugc_season":null,"pages":[{"cid":10,"part":"P1","duration":50}]}})";
    VideoDetailView out;
    StreamApiMeta meta;
    parseVideoDetailStream(resp, out, meta);
    assert(meta.parseOk && meta.code == 0 && meta.hasData);
    assert(out.collection.episodes.empty() && out.collection.currentIndex == -1);
    assert(out.pages.size() == 1);

    resp.body = R"({"code":-404,"message":"nothing"})";
    parseVideoDetailStream(resp, out, meta);
    assert(meta.parseOk && meta.hasCode && meta.code == -404 && !meta.hasData);
}

void testDetailAllWithRelatedCap() {
    HttpResponse resp;
    std::string relJson;
    for (size_t i = 0; i < kMaxRelatedVideos + 6; ++i) {
        if (i) relJson += ',';
        relJson += "{\"bvid\":\"BV1rel" + std::to_string(i) + "\",\"aid\":" + std::to_string(5000 + i) +
                   ",\"cid\":" + std::to_string(6000 + i) + ",\"title\":\"Related " + std::to_string(i) +
                   "\",\"pic\":\"http://i0.hdslb.com/r.jpg\",\"duration\":" + std::to_string(90 + i) +
                   ",\"pubdate\":1700000000,\"owner\":{\"mid\":12,\"name\":\"RelUP\"},\"stat\":{\"view\":42000,\"danmaku\":88}" +
                   (i % 2 == 0 ? ",\"rcmd_reason\":\"10万点赞\"}" : ",\"rcmd_reason\":{\"content\":\"很多人看\"}}");
    }
    resp.body = R"({"code":0,"data":{"View":{"bvid":"BV1main","aid":999,"title":"Main Video","desc":"Desc","duration":240,"pubdate":1710000000,"owner":{"mid":88,"name":"MainUP"},"stat":{"view":88888,"danmaku":123,"like":456,"coin":78,"favorite":90},"pages":[{"cid":9991,"part":"P1","duration":240}]},"Card":{"card":{"name":"Ignored"}},"Related":[)" +
                relJson + R"(]}})";
    VideoDetailView out;
    StreamApiMeta meta;
    parseVideoDetailStream(resp, out, meta);
    assert(meta.parseOk && meta.hasCode && meta.code == 0 && meta.hasData);
    assert(out.card.bvid == "BV1main" && out.card.aid == 999 && out.card.pubdate == 1710000000);
    assert(out.card.author == "MainUP" && out.card.views == 88888 && out.danmaku == 123);
    assert(out.pages.size() == 1 && out.pages[0].cid == 9991);
    assert(out.related.size() == kMaxRelatedVideos);
    assert(out.related[0].bvid == "BV1rel0" && out.related[0].views == 42000 && out.related[0].rcmdReason == "10万点赞");
    assert(out.related[1].bvid == "BV1rel1" && out.related[1].rcmdReason == "很多人看");
}

} // namespace

int main() {
    testSingleSectionAndArcSkip();
    testMultiSectionAndLargeWindowSpill();
    testNoCollectionAndErrorCode();
    testDetailAllWithRelatedCap();
    std::cout << "video_detail_stream_test ok\n";
    return 0;
}
