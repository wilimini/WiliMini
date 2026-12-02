#pragma once

#include <algorithm>
#include <cstddef>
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

// Bounded 2-page sliding window with lightweight cursor history so forward scrolling
// discards old head chunks once more than two pages are resident and upward scrolling
// can reload trimmed chunks seamlessly.
class SlidingWindow {
public:
    static constexpr size_t kMaxPages = 2;

    void clear() {
        active_.clear();
        prev_.clear();
    }

    void reset(PageCursor request, PageCursor end, size_t count) {
        active_.clear();
        prev_.clear();
        active_.push_back({std::move(request), std::move(end), count});
    }

    WindowTrim pushBack(PageCursor request, PageCursor end, size_t count, size_t selection) {
        if (active_.empty()) {
            reset(std::move(request), std::move(end), count);
            return {0, selection};
        }
        if (count == 0) {
            active_.back().end = std::move(end);
            return {0, selection};
        }
        active_.push_back({std::move(request), std::move(end), count});
        size_t trimmed = 0;
        while (active_.size() > kMaxPages) {
            PageChunk front = std::move(active_.front());
            active_.erase(active_.begin());
            trimmed += front.count;
            if (front.count > 0) prev_.push_back(std::move(front));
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
};

} // namespace pspapp
