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

    // Page 2: [0..39]
    selection = 19;
    appendPage(items, window, 2, 20, 20, true, selection);
    assert(items.size() == 40);
    assert(items.front() == 0 && items.back() == 39);
    assert(window.activePages() == 2);
    assert(!window.canStepBack());
    assert(selection == 19);

    // Page 3..6: stays capped at 40 items (2 pages)
    for (int p = 3; p <= 6; ++p) {
        selection = items.size() - 1;
        appendPage(items, window, p, (p - 1) * 20, 20, p < 6, selection);
        assert(items.size() == 40);
        assert(window.activePages() == 2);
        assert(window.totalCount() == 40);
        assert(items.front() == (p - 2) * 20);
        assert(items.back() == p * 20 - 1);
        assert(selection == 19); // shifted from 39 to 19 after trimming 20 front items
        assert(window.canStepBack());
    }
    assert(window.historyPages() == 4); // pages 1, 2, 3, 4
    assert(window.tailEnd() != nullptr);
    assert(!window.tailEnd()->hasMore);

    // Step backward from page 5+6 -> 4+5 -> 3+4 -> 2+3 -> 1+2 (using 4-column grid)
    selection = 2; // top row, column 2 of page 5
    for (int p = 4; p >= 1; --p) {
        const PageCursor* prev = window.prevRequest();
        assert(prev != nullptr);
        assert(prev->page == p);
        stepBackPage(items, window, (p - 1) * 20, 20, 4, selection);
        assert(items.size() == 40);
        assert(window.activePages() == 2);
        assert(items.front() == (p - 1) * 20);
        assert(items.back() == (p + 1) * 20 - 1);
        // Column 2 on last row of 20-item 4-column page = 16 + 2 = 18
        assert(selection == 18);
        // Tail end cursor must revert to page (p+1)'s end so forwarding later reloads (p+2).
        assert(window.tailEnd() != nullptr);
        assert(window.tailEnd()->page == p + 2);
        assert(window.tailEnd()->hasMore);
        selection = 2; // simulate moving to top row col 2 of restored page
    }
    assert(!window.canStepBack());
    assert(window.historyPages() == 0);

    // Re-scroll forward into page 3 from [page 1, page 2]
    selection = 39;
    appendPage(items, window, 3, 40, 20, true, selection);
    assert(items.size() == 40);
    assert(items.front() == 20 && items.back() == 59);
    assert(selection == 19);
    assert(window.canStepBack());
    assert(window.prevRequest()->page == 1);
}

void testEmptyPageAndRemoval() {
    std::vector<int> items;
    SlidingWindow window;
    for (int i = 0; i < 6; ++i) items.push_back(i);
    window.reset({1, "", "", 0, true}, {2, "c2", "", 6, true}, 6);
    size_t sel = 5;
    appendPage(items, window, 2, 6, 6, true, sel);
    assert(items.size() == 12);

    // Duplicate-only page (count == 0) must advance cursor without shrinking window below 2 pages.
    const WindowTrim emptyTrim = window.pushBack({3, "c3", "", 12, true}, {4, "c4", "", 18, false}, 0, sel);
    assert(emptyTrim.trimmed == 0);
    assert(window.activePages() == 2);
    assert(window.totalCount() == 12);
    assert(!window.tailEnd()->hasMore);

    // Removing one item from chunk 1 preserves accurate erase count on next pushBack.
    items.erase(items.begin() + 2);
    window.notifyRemoved(2);
    assert(window.totalCount() == 11);

    appendPage(items, window, 4, 18, 6, true, sel);
    // Page 1 had 5 remaining items after deletion; erasing 5 leaves [Page 2 (6) + Page 4 (6)] = 12.
    assert(items.size() == 12);
    assert(items.front() == 6);
    assert(window.totalCount() == 12);
}

void testGridParityAndSyncOffsets() {
    std::vector<int> items;
    SlidingWindow window;
    size_t selection = 0;

    // Simulate deduplicated odd Page 1 (19 items) + Page 2 (20 items) in a 2-column grid.
    for (int i = 0; i < 19; ++i) items.push_back(i);
    window.reset({1, "", "", 0, true}, {2, "c2", "", 20, true}, 19);
    const uint64_t initialReset = window.sync().resetGen;
    assert(initialReset >= 1);

    for (int i = 0; i < 20; ++i) items.push_back(100 + i);
    const WindowTrim t2 = window.pushBack({2, "c2", "", 20, true}, {3, "c3", "", 40, true}, 20, 15, 2);
    assert(t2.trimmed == 0 && t2.selection == 15);
    assert(items.size() == 39);

    // Mid-scroll prefetch of Page 3 while user is on right column (index 35 -> col 1).
    selection = 35;
    for (int i = 0; i < 20; ++i) items.push_back(200 + i);
    const WindowTrim t3 = window.pushBack({3, "c3", "", 40, true}, {4, "c4", "", 60, true}, 20, selection, 2);
    // Must trim an even count (18, carrying 1 item into Page 2) so all surviving items keep parity.
    assert(t3.trimmed == 18);
    assert(t3.trimmed % 2 == 0);
    assert(t3.selection == 17);
    assert((t3.selection % 2) == (selection % 2));
    items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(t3.trimmed));
    assert(items.front() == 18);
    assert(items[1] == 100);
    assert(window.totalCount() == items.size());
    assert(window.sync().shiftGen == 1);
    assert(window.sync().delta == -18);

    // Next forward prefetch of Page 4 trims carried Page 2 (21 items -> 20 trimmed, carrying 1).
    selection = t3.selection + 20; // index 37, col 1
    for (int i = 0; i < 20; ++i) items.push_back(300 + i);
    const WindowTrim t4 = window.pushBack({4, "c4", "", 60, true}, {5, "c5", "", 80, true}, 20, selection, 2);
    assert(t4.trimmed == 20);
    assert(t4.trimmed % 2 == 0);
    assert(t4.selection == 17);
    assert((t4.selection % 2) == (selection % 2));
    items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(t4.trimmed));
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
