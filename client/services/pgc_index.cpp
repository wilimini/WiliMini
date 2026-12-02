#include "pgc_index.hpp"
#include <algorithm>
#include <cctype>

namespace pspapp {
namespace {

using Json = nlohmann::json;

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string urlDecode(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      const int hi = hexValue(text[i + 1]);
      const int lo = hexValue(text[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    if (text[i] == '+') {
      out.push_back(' ');
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

std::string jsonStr(const Json &j, const char *key,
                    const std::string &fallback = {}) {
  if (!j.is_object() || !j.contains(key) || j.at(key).is_null())
    return fallback;
  const auto &v = j.at(key);
  if (v.is_string()) return v.get<std::string>();
  if (v.is_number_integer()) return v.dump();
  return fallback;
}

} // namespace

const std::vector<PgcIndexTypeInfo> &pgcIndexTypes() {
  static const std::vector<PgcIndexTypeInfo> kTypes = {
      {"1", "追番"},   {"2", "电影"}, {"5", "电视剧"},
      {"3", "纪录片"}, {"7", "综艺"}, {"102", "影视综合"},
  };
  return kTypes;
}

const char *pgcIndexTypeName(const std::string &indexType) {
  for (const auto &entry : pgcIndexTypes()) {
    if (indexType == entry.id) return entry.name;
  }
  return "追番";
}

int pgcIndexTypePosition(const std::string &indexType) {
  const auto &types = pgcIndexTypes();
  for (size_t i = 0; i < types.size(); ++i) {
    if (indexType == types[i].id) return static_cast<int>(i);
  }
  return 0;
}

PgcQueryParams parsePgcIndexUrl(const std::string &urlOrQuery) {
  PgcQueryParams params;
  std::string query = urlOrQuery;
  const size_t qpos = query.find('?');
  if (qpos != std::string::npos) {
    query = query.substr(qpos + 1);
  } else if (!query.empty() && query[0] == '/') {
    query.clear();
  }
  const size_t hash = query.find('#');
  if (hash != std::string::npos) query.resize(hash);

  size_t pos = 0;
  while (pos < query.size()) {
    size_t amp = query.find('&', pos);
    if (amp == std::string::npos) amp = query.size();
    const std::string token = query.substr(pos, amp - pos);
    pos = amp + 1;
    if (token.empty()) continue;
    const size_t eq = token.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    const std::string key = urlDecode(token.substr(0, eq));
    const std::string value = urlDecode(token.substr(eq + 1));
    if (!key.empty() && key != "page") params[key] = value;
  }

  if (params.find("type") == params.end() || params["type"].empty())
    params["type"] = "2";

  const auto itType = params.find("index_type");
  bool knownType = false;
  if (itType != params.end()) {
    for (const auto &entry : pgcIndexTypes()) {
      if (itType->second == entry.id) {
        knownType = true;
        break;
      }
    }
  }
  if (!knownType) params["index_type"] = "1";

  // Match wiliwili: default to comprehensive sort ("8") when order is omitted
  // (or "2" for index_type 102 which starts with most-played).
  if (params.find("order") == params.end() || params["order"].empty()) {
    params["order"] = params["index_type"] == "102" ? "2" : "8";
  }

  return params;
}

std::string serializePgcIndexParams(const PgcQueryParams &params) {
  std::string out;
  for (const auto &[k, v] : params) {
    if (k.empty() || k == "page") continue;
    if (!out.empty()) out.push_back('&');
    out += urlEncode(k);
    out.push_back('=');
    out += urlEncode(v);
  }
  return out;
}

ApiParams buildPgcIndexApiParams(const PgcQueryParams &params, int page) {
  ApiParams out;
  bool hasType = false;
  for (const auto &[k, v] : params) {
    if (k.empty() || k == "page") continue;
    if (k == "type") hasType = true;
    out.emplace_back(k, v);
  }
  if (!hasType) out.emplace_back("type", "2");
  out.emplace_back("page", std::to_string(std::max(1, page)));
  return out;
}

PgcIndexCondition parsePgcIndexCondition(const Json &data,
                                         const std::string &indexType) {
  PgcIndexCondition cond;
  cond.indexType = indexType;
  cond.indexName = pgcIndexTypeName(indexType);
  if (!data.is_object()) return cond;

  if (data.contains("order") && data.at("order").is_array()) {
    PgcFilterGroup order;
    order.field = "order";
    order.name = "排序";
    for (const auto &item : data.at("order")) {
      const std::string keyword = jsonStr(item, "field");
      const std::string name = jsonStr(item, "name");
      if (!keyword.empty() && !name.empty())
        order.values.push_back({keyword, name});
    }
    if (!order.values.empty()) cond.filters.push_back(std::move(order));
  }

  if (data.contains("filter") && data.at("filter").is_array()) {
    for (const auto &f : data.at("filter")) {
      PgcFilterGroup group;
      group.field = jsonStr(f, "field");
      group.name = jsonStr(f, "name", group.field);
      if (f.contains("values") && f.at("values").is_array()) {
        for (const auto &v : f.at("values")) {
          const std::string keyword = jsonStr(v, "keyword");
          const std::string name = jsonStr(v, "name");
          if (!keyword.empty() && !name.empty())
            group.values.push_back({keyword, name});
        }
      }
      if (!group.field.empty() && !group.values.empty())
        cond.filters.push_back(std::move(group));
    }
  }

  return cond;
}

std::vector<size_t> pgcSelectionsFromQuery(const PgcQueryParams &params,
                                           const PgcIndexCondition &condition) {
  std::vector<size_t> selections(condition.filters.size(), 0);
  for (size_t i = 0; i < condition.filters.size(); ++i) {
    const auto &group = condition.filters[i];
    const auto it = params.find(group.field);
    if (it == params.end()) continue;
    for (size_t k = 0; k < group.values.size(); ++k) {
      if (group.values[k].keyword == it->second) {
        selections[i] = k;
        break;
      }
    }
  }
  return selections;
}

PgcQueryParams pgcQueryFromSelections(const PgcIndexCondition &condition,
                                      const std::vector<size_t> &selections) {
  PgcQueryParams params;
  params["type"] = "2";
  params["index_type"] = condition.indexType;
  for (size_t i = 0; i < condition.filters.size(); ++i) {
    const auto &group = condition.filters[i];
    if (group.values.empty()) continue;
    const size_t sel = i < selections.size()
                           ? std::min(selections[i], group.values.size() - 1)
                           : 0;
    params[group.field] = group.values[sel].keyword;
  }
  return params;
}

std::vector<std::string>
pgcActiveFilterLabels(const PgcQueryParams &params,
                      const PgcIndexCondition *condition) {
  const auto itType = params.find("index_type");
  const std::string indexType = itType != params.end() ? itType->second : "1";
  std::vector<std::string> labels;
  labels.push_back(condition && !condition->indexName.empty()
                       ? condition->indexName
                       : pgcIndexTypeName(indexType));
  if (!condition) return labels;

  for (const auto &group : condition->filters) {
    const auto it = params.find(group.field);
    if (it == params.end()) continue;
    for (size_t k = 0; k < group.values.size(); ++k) {
      if (group.values[k].keyword == it->second) {
        if (k != 0) labels.push_back(group.values[k].name);
        break;
      }
    }
  }
  return labels;
}

} // namespace pspapp
