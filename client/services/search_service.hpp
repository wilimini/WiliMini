#pragma once
#include "../api/wiliwili/bilibili/result/search_result.h"
#include "bilibili_api.hpp"
#include <cstdint>

namespace pspapp {
enum class SearchType { Video = 0, Bangumi = 1, Cinema = 2 };

inline const char *searchTypeParam(SearchType type) {
    switch (type) {
    case SearchType::Bangumi: return "media_bangumi";
    case SearchType::Cinema: return "media_ft";
    default: return "video";
    }
}

inline const char *searchTypeLabel(SearchType type) {
    switch (type) {
    case SearchType::Bangumi: return "番剧";
    case SearchType::Cinema: return "影视";
    default: return "视频";
    }
}

struct SearchRequest {
    std::string keyword;
    unsigned page = 1;
    uint64_t generation = 0;
    SearchType type = SearchType::Video;
};
struct SearchPage {
    SearchRequest request;
    std::vector<bilibili::VideoItemSearchResult> videos;
    bool hasMore = false;
};
struct SearchTopic {
    std::string keyword, title;
};
class SearchService {
  public:
    explicit SearchService(BilibiliApi &api) : api_(api) {}
    Result<SearchPage> search(const SearchRequest &request);
    Result<std::vector<SearchTopic>> topics();

  private:
    BilibiliApi &api_;
};
} // namespace pspapp
