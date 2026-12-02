#pragma once

#include "bilibili_api.hpp"
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace pspapp {

struct PgcFilterOption {
  std::string keyword; // API parameter value, e.g. "-1", "2", "1,6,7", "[2026,2027)"
  std::string name;    // Display label, e.g. "全部地区", "日本", "国产", "2026"
};

struct PgcFilterGroup {
  std::string field; // API parameter name, e.g. "order", "area", "style_id", "year"
  std::string name;  // Row label, e.g. "排序", "地区", "风格", "年份"
  std::vector<PgcFilterOption> values;
};

struct PgcIndexCondition {
  std::string indexType; // "1", "2", "5", "3", "7", "102"
  std::string indexName; // "追番", "电影", "电视剧", "纪录片", "综艺", "影视综合"
  std::vector<PgcFilterGroup> filters;
};

struct PgcIndexTypeInfo {
  const char *id;
  const char *name;
};

using PgcQueryParams = std::map<std::string, std::string>;

// Exact category order and labels from wiliwili's PGCIndexActivity.
const std::vector<PgcIndexTypeInfo> &pgcIndexTypes();
const char *pgcIndexTypeName(const std::string &indexType);
int pgcIndexTypePosition(const std::string &indexType);

// Parses a wiliwili/Bilibili PGC filter URL (e.g. "/page/home/bangumi/more?type=2&index_type=1&area=2")
// or bare query string into normalized query parameters.
PgcQueryParams parsePgcIndexUrl(const std::string &urlOrQuery);

// Serializes normalized query parameters into an encoded query string for BrowseRequest::aux.
std::string serializePgcIndexParams(const PgcQueryParams &params);

// Builds query parameters for /pgc/page/index/result at the given 1-based page.
ApiParams buildPgcIndexApiParams(const PgcQueryParams &params, int page);

// Parses /pgc/page/index/condition JSON data into PgcIndexCondition.
PgcIndexCondition parsePgcIndexCondition(const nlohmann::json &data,
                                         const std::string &indexType);

// Maps query parameters to per-row selected option indices (defaults to 0 when unspecified).
std::vector<size_t> pgcSelectionsFromQuery(const PgcQueryParams &params,
                                           const PgcIndexCondition &condition);

// Builds query parameters from a condition and per-row selected indices (mirrors wiliwili IndexView::getData).
PgcQueryParams pgcQueryFromSelections(const PgcIndexCondition &condition,
                                      const std::vector<size_t> &selections);

// Produces human-readable active filter labels for the top bar (category name + non-default filters).
std::vector<std::string> pgcActiveFilterLabels(const PgcQueryParams &params,
                                               const PgcIndexCondition *condition);

} // namespace pspapp
