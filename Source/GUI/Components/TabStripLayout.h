#pragma once
#include <algorithm>

namespace synthcat::gui
{
    // Pure, independently testable geometry policy. Widths include 2 px cell gutter.
    // In overflow, show whole tabs only; navigation arrows occupy 24 px each.
    struct TabStripLayout
    {
        static constexpr int arrowWidth = 24;
        static constexpr int minCellWidth = 72;
        bool compact = false, overflow = false;
        int first = 0, count = 0, available = 0;

        static TabStripLayout calculate (int width, int total, int fullCell, int compactCell,
                                         int firstRequested = 0, int reveal = -1) noexcept
        {
            TabStripLayout r;
            width = std::max (0, width);
            if (total <= 0) return r;
            compactCell = std::max (minCellWidth, compactCell);
            fullCell = std::max (compactCell, fullCell);
            r.compact = width / total < fullCell;
            r.overflow = width / total < compactCell;
            r.available = std::max (0, width - (r.overflow ? 2 * arrowWidth : 0));
            r.count = std::min (total, r.available / (r.compact ? compactCell : fullCell));
            if (r.count == 0) return r;
            r.first = std::clamp (firstRequested, 0, total - r.count);
            if (reveal >= 0 && reveal < total)
            {
                if (reveal < r.first) r.first = reveal;
                else if (reveal >= r.first + r.count) r.first = reveal - r.count + 1;
            }
            return r;
        }

        bool contains (int index) const noexcept { return index >= first && index < first + count; }
    };
}
