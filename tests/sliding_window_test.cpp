#include "sliding_window.hpp"

#include <cassert>
#include <vector>

namespace {

using pspapp::PageCursor;
using pspapp::SlidingWindow;
using pspapp::WindowTrim;

void appendPage(std::vector<int>& items, SlidingWindow& window,
                int pageNum, int startVal, int count, bool hasMore, size_t& selection) {
    PageCursor req{pageNum, "c" + std::to_string(pageNum), "a" + std::to_string(pageNum),
                   (pageNum - 1) * 20, true};
    PageCursor end{pageNum + 1, "c" + std::to_string(pageNum + 1), "a" + std::to_string(pageNum + 1),
                   pageNum * 20, hasMore};
    for (int i = 0; i < count; ++i) items.push_back(startVal + i);
    const WindowTrim trim = window.pushBack(std::move(req), std::move(end),
                                            static_cast<size_t>(count), selection);
    if (trim.trimmed > 0)
        items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(trim.trimmed));
    selection = trim.selection;
}

void stepBackPage(std::vector<int>& items, SlidingWindow& window,
                  int startVal, int count, size_t columns, size_t& selection) {
    const PageCursor* prev = window.prevRequest();
    assert(prev != nullptr);
    const PageCursor req = *prev;
    const PageCursor end{req.page + 1, "c" + std::to_string(req.page + 1),
                         "a" + std::to_string(req.page + 1), req.page * 20, true};
    std::vector<int> restored;
    for (int i = 0; i < count; ++i) restored.push_back(startVal + i);
    items.insert(items.begin(), restored.begin(), restored.end());
    const WindowTrim trim = window.pushFront(req, end, static_cast<size_t>(count),
                                             columns, selection);
    if (trim.trimmed > 0)
        items.erase(items.end() - static_cast<std::ptrdiff_t>(trim.trimmed), items.end());
    selection = trim.selection;
}

void testForwardAndBackwardMultiPage() {
    std::vector<int> items;
    SlidingWindow window;
    size_t selection = 0;

    // Initial page 1: [0..19]
    for (int i = 0; i < 20; ++i) items.push_back(i);
    window.reset({1, "", "", 0, true}, {2, "c2", "a2", 20, true}, 20);
    assert(items.size() == 20);
    assert(window.activePages() == 1);
    assert(!window.canStepBack());

    // Pages 2..4: grow up to kMaxPages (4 pages = 80 items) without trimming
    for (int p = 2; p <= 4; ++p) {
        selection = items.size() - 1;
        appendPage(items, window, p, (p - 1) * 20, 20, true, selection);
        assert(items.size() == static_cast<size_t>(p * 20));
        assert(items.front() == 0 && items.back() == p * 20 - 1);
        assert(window.activePages() == static_cast<size_t>(p));
        assert(!window.canStepBack());
    }

    // Pages 5..8: stays capped at 80 items (4 pages)
    for (int p = 5; p <= 8; ++p) {
        selection = items.size() - 1;
        appendPage(items, window, p, (p - 1) * 20, 20, p < 8, selection);
        assert(items.size() == 80);
        assert(window.activePages() == 4);
        assert(window.totalCount() == 80);
        assert(items.front() == (p - 4) * 20);
        assert(items.back() == p * 20 - 1);
        assert(selection == 59); // shifted from 79 to 59 after trimming 20 front items
        assert(window.canStepBack());
    }
    assert(window.historyPages() == 4); // pages 1, 2, 3, 4
    assert(window.tailEnd() != nullptr);
    assert(!window.tailEnd()->hasMore);

    // Step backward from pages 5..8 -> 4..7 -> 3..6 -> 2..5 -> 1..4 (using 4-column grid)
    selection = 2; // top row, column 2 of page 5
    for (int p = 4; p >= 1; --p) {
        const PageCursor* prev = window.prevRequest();
        assert(prev != nullptr);
        assert(prev->page == p);
        stepBackPage(items, window, (p - 1) * 20, 20, 4, selection);
        assert(items.size() == 80);
        assert(window.activePages() == 4);
        assert(items.front() == (p - 1) * 20);
        assert(items.back() == (p + 3) * 20 - 1);
        // Column 2 on last row of 20-item 4-column page = 16 + 2 = 18
        assert(selection == 18);
        // Tail end cursor must revert to page (p+3)'s end so forwarding later reloads (p+4).
        assert(window.tailEnd() != nullptr);
        assert(window.tailEnd()->page == p + 4);
        assert(window.tailEnd()->hasMore);
        selection = 2; // simulate moving to top row col 2 of restored page
    }
    assert(!window.canStepBack());
    assert(window.historyPages() == 0);

    // Re-scroll forward into page 5 from [page 1..4]
    selection = 79;
    appendPage(items, window, 5, 80, 20, true, selection);
    assert(items.size() == 80);
    assert(items.front() == 20 && items.back() == 99);
    assert(selection == 59);
    assert(window.canStepBack());
    assert(window.prevRequest()->page == 1);
}

void testEmptyPageAndRemoval() {
    std::vector<int> items;
    SlidingWindow window;
    for (int i = 0; i < 6; ++i) items.push_back(i);
    window.reset({1, "", "", 0, true}, {2, "c2", "", 6, true}, 6);
    size_t sel = 5;
    for (int p = 2; p <= 4; ++p) appendPage(items, window, p, (p - 1) * 6, 6, true, sel);
    assert(items.size() == 24);

    // Duplicate-only page (count == 0) must advance cursor without shrinking window below 4 pages.
    const WindowTrim emptyTrim = window.pushBack({5, "c5", "", 24, true}, {6, "c6", "", 30, false}, 0, sel);
    assert(emptyTrim.trimmed == 0);
    assert(window.activePages() == 4);
    assert(window.totalCount() == 24);
    assert(!window.tailEnd()->hasMore);

    // Removing one item from chunk 1 preserves accurate erase count on next pushBack.
    items.erase(items.begin() + 2);
    window.notifyRemoved(2);
    assert(window.totalCount() == 23);

    appendPage(items, window, 6, 30, 6, true, sel);
    // Page 1 had 5 remaining items after deletion; erasing 5 leaves [Pages 2, 3, 4, 6] = 24.
    assert(items.size() == 24);
    assert(items.front() == 6);
    assert(window.totalCount() == 24);
}

void testGridParityAndSyncOffsets() {
    std::vector<int> items;
    SlidingWindow window;
    size_t selection = 0;

    // Simulate deduplicated odd Page 1 (19 items) + Pages 2..4 (20 items each) in a 2-column grid.
    for (int i = 0; i < 19; ++i) items.push_back(i);
    window.reset({1, "", "", 0, true}, {2, "c2", "", 20, true}, 19);
    const uint64_t initialReset = window.sync().resetGen;
    assert(initialReset >= 1);

    for (int p = 2; p <= 4; ++p) {
        for (int i = 0; i < 20; ++i) items.push_back(p * 100 + i);
        const WindowTrim t = window.pushBack({p, "", "", (p - 1) * 20, true}, {p + 1, "", "", p * 20, true}, 20, 15, 2);
        assert(t.trimmed == 0 && t.selection == 15);
    }
    assert(items.size() == 79);

    // Mid-scroll prefetch of Page 5 while user is on right column (index 75 -> col 1).
    selection = 75;
    for (int i = 0; i < 20; ++i) items.push_back(500 + i);
    const WindowTrim t5 = window.pushBack({5, "c5", "", 80, true}, {6, "c6", "", 100, true}, 20, selection, 2);
    // Must trim an even count (18, carrying 1 item into Page 2) so all surviving items keep parity.
    assert(t5.trimmed == 18);
    assert(t5.trimmed % 2 == 0);
    assert(t5.selection == 57);
    assert((t5.selection % 2) == (selection % 2));
    items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(t5.trimmed));
    assert(items.front() == 18);
    assert(items[1] == 200);
    assert(window.totalCount() == items.size());
    assert(window.sync().shiftGen == 1);
    assert(window.sync().delta == -18);

    // Next forward prefetch of Page 6 trims carried Page 2 (21 items -> 20 trimmed, carrying 1).
    selection = t5.selection + 20; // index 77, col 1
    for (int i = 0; i < 20; ++i) items.push_back(600 + i);
    const WindowTrim t6 = window.pushBack({6, "c6", "", 100, true}, {7, "c7", "", 120, true}, 20, selection, 2);
    assert(t6.trimmed == 20);
    assert(t6.trimmed % 2 == 0);
    assert(t6.selection == 57);
    assert((t6.selection % 2) == (selection % 2));
    items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(t6.trimmed));
    assert(window.totalCount() == items.size());
    assert(window.sync().shiftGen == 2);
    assert(window.sync().delta == -20);

    // Variable-height layout pixel delta verification (forward trim + backward prepend).
    const std::vector<int> prevTops{4, 80, 170, 260, 350};
    const std::vector<int> afterTrimTops{4, 94, 184, 270};
    float deltaPx = 0.f;
    assert(pspapp::windowVariableDeltaPx(-2, prevTops, afterTrimTops, deltaPx));
    assert(deltaPx == -166.f); // 4 - 170: item 2 moved from y=170 to y=4
    assert(pspapp::windowVariableDeltaPx(2, afterTrimTops, prevTops, deltaPx));
    assert(deltaPx == +166.f); // 170 - 4: old item 0 moved from y=4 to y=170
    assert(!pspapp::windowVariableDeltaPx(-10, prevTops, afterTrimTops, deltaPx));

    // Stepping backward reports positive delta and increments resetGen on clear/reset.
    selection = 1; // col 1 on carried Page 2
    stepBackPage(items, window, 100, 20, 2, selection);
    assert(window.sync().shiftGen == 3);
    assert(window.sync().delta == 20);
    window.clear();
    assert(window.sync().resetGen > initialReset);
}

} // namespace

int main() {
    testForwardAndBackwardMultiPage();
    testEmptyPageAndRemoval();
    testGridParityAndSyncOffsets();
    return 0;
}
