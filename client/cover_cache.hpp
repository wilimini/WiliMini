#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pspapp {

// Thread-safe in-memory LRU cache of compressed cover JPEG payloads.
// Covers are never written to or read from Memory Stick storage.
void coverCacheSetBudget(size_t maxBytes, size_t maxEntries);
void coverCachePut(const std::string& key, std::vector<uint8_t> bytes);
bool coverCacheHas(const std::string& key);
bool coverCacheGet(const std::string& key, std::shared_ptr<const std::vector<uint8_t>>& out);
void coverCacheStats(size_t* entries, uint64_t* bytes);
void coverCacheClear();

} // namespace pspapp
