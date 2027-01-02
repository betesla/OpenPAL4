#pragma once
#include "home.h"

namespace pal4::launcher::ui {
// Native adapters keep their command names. Focus and hit testing use the
// visual index, including when a shared row moves or a capability is absent.
constexpr int homeIndex(HomeAction action) {
    for (int i = 0; i < int(homeItems.size()); ++i)
        if (homeItems[i].action == action) return i;
    return -1;
}
inline constexpr int crashIndex = int(homeItems.size()), versionIndex = crashIndex + 1,
                     themeIndex = versionIndex + 1, updateIndex = themeIndex + 1, resumeIndex = updateIndex + 1;
struct HomeVisibility {
    bool crash, version, update, canExit;
    bool resume{}, stacked{};
};

constexpr int moveHome(int current, int dx, int dy, HomeVisibility visible) {
    // Traverse visible rows on a ring. Within a row, place the focus nearest
    // the previous column centre. A single wide action is centred.
    struct Row { int start, count; };
    std::array<Row, homeItems.size() + 3> rows{};
    std::array<int, resumeIndex + 1> order{};
    int count = 0, size = 0, from = -1, column = 0, last = -1;
    auto add = [&](int index, int y) {
        if (!count || y != last) rows[count++] = {size, 0};
        last = y;
        if (index == current) {
            from = count - 1;
            column = rows[from].count;
        }
        order[size++] = index;
        ++rows[count - 1].count;
    };
    if (visible.version) add(versionIndex, 0);
    add(themeIndex, 0);
    if (visible.update) add(updateIndex, 0);
    if (visible.resume) add(resumeIndex, 1);
    for (int i = 0; i < crashIndex; ++i) {
        const auto &item = homeItems[i];
        if (!visible.canExit && item.action == HomeAction::Exit) continue;
        if (item.footer && visible.crash && last != item.box.y) add(crashIndex, crashBox.y);
        add(i, visible.stacked && !item.footer ? i + 2 : item.box.y);
    }
    if (from < 0) return homeIndex(HomeAction::Play);
    const auto row = rows[from];
    if (dx) return order[row.start + (column + row.count + (dx > 0 ? 1 : -1)) % row.count];
    if (!dy) return current;
    const auto next = rows[(from + count + (dy > 0 ? 1 : -1)) % count];
    int target = ((2 * column + 1) * next.count - 1) / (2 * row.count);
    // The tool strip is right aligned, even when it contains a single icon.
    if (!from && row.count == 1) target = next.count - 1;
    return order[next.start + target];
}
} // namespace pal4::launcher::ui
