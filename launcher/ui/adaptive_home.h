#pragma once
#include "home.h"
#include <algorithm>

namespace pal4::launcher::ui {
// Logical points. The scroll body and fixed footer use the same generated
// rows as Android. Optional rows occupy no space when hidden.
struct AdaptiveHome {
    std::array<Rect, int(HomeSlot::COUNT)> boxes{};
    int viewport{}, content{}, arrangement{};
    Rect& operator[](HomeSlot slot) { return boxes[int(slot)]; }
    Rect operator[](HomeSlot slot) const { return boxes[int(slot)]; }
};

inline AdaptiveHome layoutHome(int w, int h, bool resume, bool crash, bool update, bool canExit) {
    using S = HomeSlot;
    AdaptiveHome out;
    const int mode = out.arrangement = homeArrangement(float(w));
    const int x = std::max(homeInset(mode), (w - 1080) / 2);
    const int span = w - 2*x;
    int body = 14, fixed = 0;
    for (const auto& row : homeRows) {
        const auto first = row.slots[0];
        if (first == S::TITLE) {
            int toolX = w - x;
            if (update) {
                toolX -= 48;
                out[S::UPDATE] = {toolX, body + (mode ? 52 : 0), 48, 48};
                toolX -= 8;
            }
            toolX -= 48;
            out[S::THEME] = {toolX, body + (mode ? 52 : 0), 48, 48};
            const int end = mode ? w-x : toolX-10;
            const int version = mode == 2 ? 110 : 128;
            out[S::TITLE] = {x, body, end-x-version-6, 46};
            out[S::VERSION] = {end-version, body, version, 46};
            if (mode) out[S::STORAGE] = {x, body+52, toolX-x-8, 48};
            else if (span >= 690) {
                out[S::TITLE].w -= 184;
                out[S::VERSION].x -= 184;
                out[S::STORAGE] = {end-174, body, 174, 48};
            }
            body += mode ? 104 : 54;
            continue;
        }
        if ((first == S::RESUME && !resume) || (first == S::CRASH && !crash)) continue;
        int& y = row.pinned ? fixed : body;
        y += row.gap / 2;
        const bool stack = mode && !row.pinned && row.count > 1;
        const int count = stack ? 1 : row.count - (!canExit && row.pinned && row.count > 1);
        const int gap = row.spacing/2, available = span - gap*(count-1);
        const int height = first == S::DISCLAIMER ? (span < 350 ? 40 : 24) :
            first == S::STATUS ? 52 : std::max(row.height / 2, row.pinned ? 48 : 60);
        for (int i=0, col=0; i<row.count; ++i) {
            const auto slot = row.slots[i];
            if (slot == S::EXIT && !canExit) continue;
            if (stack && i) y += height + rowGap/2;
            const int left = col*available/count, right = (col+1)*available/count;
            out[slot] = {x + left + col*gap, y, right-left, height};
            if (!stack) ++col;
        }
        y += height;
    }
    out.viewport = std::max(1, h - fixed - 12);
    out.content = body + 8;
    for (const auto& row : homeRows) if (row.pinned)
        for (int i=0; i<row.count; ++i) {
            auto& box = out[row.slots[i]];
            if (box.h) box.y += out.viewport;
        }
    return out;
}
} // namespace pal4::launcher::ui
