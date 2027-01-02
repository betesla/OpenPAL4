#pragma once
#include "launcher/ui/home_navigation.h"
#include "ports/switch/tap.h"

namespace pal4::switch_game {
namespace ui = launcher::ui;
using HitBox = ui::Rect;
static_assert(touchWidth == ui::width && touchHeight == ui::height);
enum class Page { home, details, data, settings, install, saves, replace, about, help, crash, manage, lan };
enum class TapAction { none, confirm, back, toggle, next, previous, theme, language };
inline constexpr ui::Rect LanguageBox{492,30,190,56};
enum class Item {
    play = ui::homeIndex(ui::HomeAction::Play), settings = ui::homeIndex(ui::HomeAction::Settings),
    data = ui::homeIndex(ui::HomeAction::Data), about = ui::homeIndex(ui::HomeAction::About),
    help = ui::homeIndex(ui::HomeAction::Help), exit = ui::homeIndex(ui::HomeAction::Exit),
    crash = ui::crashIndex, theme = ui::themeIndex, update = ui::updateIndex,
    none = -1, manageSaves = ui::resumeIndex + 1, lan
};
struct LauncherHit {
    TapAction action = TapAction::none;
    Item item = Item::none;
};
struct Extras {
    bool update{}, crash{};
};
inline constexpr HitBox Accept{72, 626, 260, 62}, Back{980, 626, 228, 62};
inline constexpr HitBox Prev{380, 626, 205, 62}, Next{620, 626, 205, 62};
inline constexpr HitBox Option{72, 270, 650, 58};
inline constexpr HitBox Replace{380, 626, 360, 62};
inline constexpr HitBox ImportChoice(int i) { return {72,214+i*126,1136,106}; }
constexpr Item ManageItem(int i) {
    if (i == int(ui::dataChoices.size())) return Item::lan;
    return ui::dataChoices[i].saves ? Item::manageSaves : Item::data;
}
constexpr int ManageCount = int(ui::dataChoices.size()) + 1;
constexpr int ManageStep(int index, int dy) { return (index + dy + ManageCount) % ManageCount; }
constexpr bool Contains(HitBox b, Tap p) {
    return p.x >= b.x && p.x < b.x+b.w && p.y >= b.y && p.y < b.y+b.h;
}
constexpr bool Scrollable(Page page) {
    return page == Page::details || page == Page::about || page == Page::help;
}
constexpr bool Files(Page page) { return page == Page::data || page == Page::saves; }

constexpr Item Move(Item item, int dx, int dy, Extras extras) {
    return Item(ui::moveHome(int(item), dx, dy, {extras.crash, false, extras.update, true}));
}
constexpr LauncherHit LauncherTap(Tap p, Page page, bool busy, bool hasFiles, Extras extras = {}) {
    if (Contains(ui::themeBox,p)) return {TapAction::theme};
    if (busy) return {Contains(Back,p) ? TapAction::back : TapAction::none};
    if (page == Page::home && Contains(LanguageBox,p)) return {TapAction::language};
    if (page == Page::home) {
        for (const auto &item : ui::homeItems)
            if (Contains(item.box, p)) return {TapAction::confirm, Item(ui::homeIndex(item.action))};
        if (extras.update && Contains(ui::updateBox, p)) return {TapAction::confirm, Item::update};
        if (extras.crash && Contains(ui::crashBox, p)) return {TapAction::confirm, Item::crash};
        if (Contains(ui::statusBox, p)) return {TapAction::confirm, Item::help};
        return {};
    }
    if (Contains(Back,p)) return {TapAction::back};
    if (page == Page::manage) {
        for (int i = 0; i < ManageCount; ++i)
            if (Contains(ImportChoice(i),p))
                return {TapAction::confirm,ManageItem(i)};
        return {};
    }
    if (page == Page::replace)
        return {Contains(Replace,p) && hasFiles ? TapAction::confirm : TapAction::none};
    if (page == Page::settings || page == Page::lan) return {}; // Dedicated page hit tests.
    if (Files(page) && !hasFiles) return {};
    if (Files(page) && Contains(Option,p)) return {TapAction::toggle};
    if (Files(page) || Scrollable(page)) {
        if (Contains(Prev,p)) return {TapAction::previous};
        if (Contains(Next,p)) return {TapAction::next};
    }
    if (page != Page::about && page != Page::help && Contains(Accept,p)) return {TapAction::confirm};
    return {};
}
} // namespace pal4::switch_game
