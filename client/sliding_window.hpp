#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pspapp {

// Request/response pagination cursor for one loaded page chunk.
struct PageCursor {
    int page = 1;
    std::string cursor;
    std::string aux;
    int next = 0;
    bool hasMore = false;
};

struct PageChunk {
    PageCursor request;
    PageCursor end;
    size_t count = 0;
};

struct WindowTrim {
    size_t trimmed = 0;
    size_t selection = 0;
};

struct WindowSync {
    uint64_t resetGen = 0;
    uint64_t shiftGen = 0;
    std::ptrdiff_t delta = 0;
};

// Computes the pixel offset delta after `delta` items are prepended (> 0) or trimmed (< 0)
// from a variable-height list whose previous item tops are in `prevTops` and current tops in `curTops`.
inline bool windowVariableDeltaPx(std::ptrdiff_t delta, const std::vector<int>& prevTops,
                                  const std::vector<int>& curTops, float& deltaPxOut) {
    if (delta < 0) {
        const size_t trimmed = static_cast<size_t>(-delta);
        if (trimmed >= prevTops.size() || curTops.empty()) return false;
        deltaPxOut = static_cast<float>(curTops[0] - prevTops[trimmed]);
        return true;
    }
    if (delta > 0) {
        const size_t inserted = static_cast<size_t>(delta);
        if (prevTops.empty() || inserted >= curTops.size()) return false;
        deltaPxOut = static_cast<float>(curTops[inserted] - prevTops[0]);
        return true;
    }
    deltaPxOut = 0.f;
    return true;
}

// Bounded 4-page sliding window with lightweight cursor history so forward scrolling
// discards old head chunks once more than four pages are resident and upward scrolling
// can reload trimmed chunks seamlessly.
class SlidingWindow {
public:
    static constexpr size_t kMaxPages = 4;

    void clear() {
        active_.clear();
        prev_.clear();
        ++sync_.resetGen;
        sync_.delta = 0;
    }

    void reset(PageCursor request, PageCursor end, size_t count) {
        active_.clear();
        prev_.clear();
        active_.push_back({std::move(request), std::move(end), count});
        ++sync_.resetGen;
        sync_.delta = 0;
    }

    WindowTrim pushBack(PageCursor request, PageCursor end, size_t count, size_t selection,
                        size_t columns = 1) {
        if (active_.empty()) {
            reset(std::move(request), std::move(end), count);
            return {0, selection};
        }
        if (count == 0) {
            active_.back().end = std::move(end);
            return {0, selection};
        }
        active_.push_back({std::move(request), std::move(end), count});
        size_t rawTrim = 0;
        std::vector<PageChunk> evicted;
        while (active_.size() > kMaxPages) {
            PageChunk front = std::move(active_.front());
            active_.erase(active_.begin());
            rawTrim += front.count;
            if (front.count > 0) evicted.push_back(std::move(front));
        }
        // Keep the trimmed front count aligned to complete grid rows so deduplicated odd
        // chunks never shift surviving cards between left and right columns.
        const size_t cols = std::max<size_t>(1, columns);
        const size_t carry = rawTrim % cols;
        const size_t trimmed = rawTrim - carry;
        if (carry > 0 && !active_.empty()) active_.front().count += carry;
        if (trimmed > 0) {
            for (auto& chunk : evicted) prev_.push_back(std::move(chunk));
            ++sync_.shiftGen;
            sync_.delta = -static_cast<std::ptrdiff_t>(trimmed);
        }
        const size_t adjusted = selection >= trimmed ? selection - trimmed : 0;
        return {trimmed, adjusted};
    }

    bool canStepBack() const { return !prev_.empty(); }

    const PageCursor* prevRequest() const {
        return prev_.empty() ? nullptr : &prev_.back().request;
    }

    WindowTrim pushFront(PageCursor request, PageCursor end, size_t count,
                         size_t columns, size_t oldSelection) {
        if (!prev_.empty()) prev_.pop_back();
        if (active_.empty()) {
            reset(std::move(request), std::move(end), count);
            return {0, 0};
        }
        if (count == 0) {
            return {0, oldSelection};
        }
        active_.insert(active_.begin(), {std::move(request), std::move(end), count});
        size_t trimmedBack = 0;
        while (active_.size() > kMaxPages) {
            trimmedBack += active_.back().count;
            active_.pop_back();
        }
        ++sync_.shiftGen;
        sync_.delta = static_cast<std::ptrdiff_t>(count);
        const size_t cols = std::max<size_t>(1, columns);
        const size_t col = oldSelection % cols;
        size_t landed = count - 1;
        if (count > cols) {
            const size_t rowStart = ((count - 1) / cols) * cols;
            landed = std::min(count - 1, rowStart + col);
        } else {
            landed = std::min(count - 1, col);
        }
        return {trimmedBack, landed};
    }

    const WindowSync& sync() const { return sync_; }

    const PageCursor* tailEnd() const {
        return active_.empty() ? nullptr : &active_.back().end;
    }

    void notifyRemoved(size_t index) {
        size_t offset = 0;
        for (auto& chunk : active_) {
            if (index < offset + chunk.count) {
                if (chunk.count > 0) --chunk.count;
                return;
            }
            offset += chunk.count;
        }
    }

    size_t activePages() const { return active_.size(); }
    size_t historyPages() const { return prev_.size(); }
    size_t totalCount() const {
        size_t sum = 0;
        for (const auto& chunk : active_) sum += chunk.count;
        return sum;
    }

private:
    std::vector<PageChunk> active_;
    std::vector<PageChunk> prev_;
    WindowSync sync_;
};

} // namespace pspapp
