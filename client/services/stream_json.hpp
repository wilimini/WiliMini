#pragma once
#include "bilibili_api.hpp"
#include "community_service.hpp"
#include "../navigation.hpp"
#include <cstddef>
#include <cstdint>

namespace pspapp {

// Episodes kept in RAM per sliding window for BrowseKind::Season (multiple of 3).
inline constexpr size_t kSeasonWindowSize = 60;
#ifndef BILI_EXTENDED_FEATURES
#define BILI_EXTENDED_FEATURES 1
#endif
// Maximum collection episodes kept in RAM for VideoDetailView::collection.
inline constexpr size_t kMaxCollectionEpisodes = BILI_EXTENDED_FEATURES ? 500 : 120;
// Maximum related videos kept in RAM for VideoDetailView::related (Plan C detail strip).
inline constexpr size_t kMaxRelatedVideos = 8;

// Pull-parses /pgc/view/pc/season with nlohmann::json::sax_parse (from RAM or a
// spilled temporary file) without constructing a DOM tree, keeping only episodes
// in [windowOffset, windowOffset + windowSize).
void parseSeasonStream(const HttpResponse &response, uint64_t seasonId,
                       size_t windowOffset, size_t windowSize,
                       BrowsePage &out, StreamApiMeta &meta);

// Pull-parses /x/web-interface/view with nlohmann::json::sax_parse (from RAM or
// a spilled temporary file) without building a DOM tree, skipping heavy
// per-episode `arc` objects inside `data.ugc_season`.
void parseVideoDetailStream(const HttpResponse &response,
                            VideoDetailView &out, StreamApiMeta &meta);

} // namespace pspapp
