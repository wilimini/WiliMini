#include "cover_cache.hpp"

#include <list>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace pspapp {
namespace {

struct Entry {
    std::string key;
    std::shared_ptr<const std::vector<uint8_t>> data;
};

std::mutex cacheMutex;
std::list<Entry> lruList;
std::unordered_map<std::string, std::list<Entry>::iterator> lruIndex;
size_t totalBytes = 0;
size_t budgetBytes = 1024 * 1024; // 1 MiB default (~100-130 covers)
size_t budgetEntries = 128;

void evictLocked() {
    while (!lruList.empty() && (totalBytes > budgetBytes || lruList.size() > budgetEntries)) {
        auto& victim = lruList.back();
        if (victim.data) totalBytes -= victim.data->size();
        lruIndex.erase(victim.key);
        lruList.pop_back();
    }
}

} // namespace

void coverCacheSetBudget(size_t maxBytes, size_t maxEntries) {
    std::lock_guard<std::mutex> lock(cacheMutex);
    budgetBytes = maxBytes;
    budgetEntries = maxEntries;
    evictLocked();
}

void coverCachePut(const std::string& key, std::vector<uint8_t> bytes) {
    if (key.empty() || bytes.size() < 64) return;
    auto shared = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (shared->size() > budgetBytes || budgetEntries == 0) return;
    const auto found = lruIndex.find(key);
    if (found != lruIndex.end()) {
        if (found->second->data) totalBytes -= found->second->data->size();
        lruList.erase(found->second);
        lruIndex.erase(found);
    }
    totalBytes += shared->size();
    lruList.push_front(Entry{key, std::move(shared)});
    lruIndex[key] = lruList.begin();
    evictLocked();
}

bool coverCacheHas(const std::string& key) {
    if (key.empty()) return false;
    std::lock_guard<std::mutex> lock(cacheMutex);
    return lruIndex.find(key) != lruIndex.end();
}

bool coverCacheGet(const std::string& key, std::shared_ptr<const std::vector<uint8_t>>& out) {
    if (key.empty()) return false;
    std::lock_guard<std::mutex> lock(cacheMutex);
    const auto found = lruIndex.find(key);
    if (found == lruIndex.end()) return false;
    lruList.splice(lruList.begin(), lruList, found->second);
    out = found->second->data;
    return static_cast<bool>(out);
}

void coverCacheStats(size_t* entries, uint64_t* bytes) {
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (entries) *entries = lruList.size();
    if (bytes) *bytes = totalBytes;
}

void coverCacheClear() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    lruIndex.clear();
    lruList.clear();
    totalBytes = 0;
}

} // namespace pspapp
