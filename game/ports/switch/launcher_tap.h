#pragma once
#include "tap.h"

namespace pal4::switch_game {
enum class TapAction { none, confirm, back, toggle, next, previous, quality };
struct LauncherHit {
    TapAction action = TapAction::none;
    int row = -1;
};
struct HitBox {
    int x, y, w, h;
    constexpr bool contains(Tap p) const {
        return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h;
    }
};
inline constexpr HitBox Accept{70, 640, 245, 60}, Back{980, 640, 230, 60};
inline constexpr HitBox Prev{380, 640, 205, 60}, Next{620, 640, 205, 60};
inline constexpr HitBox Option{70, 259, 650, 58}, Quality{70, 195, 640, 65};
inline constexpr HitBox Replace{380, 640, 360, 60};
inline constexpr HitBox MenuRow(int i) { return {70, 130 + i*76, 840, 68}; }
constexpr LauncherHit LauncherTap(Tap p, int mode, bool busy, bool hasFiles) {
    if (busy) return {Back.contains(p) ? TapAction::back : TapAction::none};
    if (mode == 0) {
        for (int i=0; i<6; ++i)
            if (MenuRow(i).contains(p)) return {TapAction::confirm, i};
        return {};
    }
    if (Back.contains(p)) return {TapAction::back};
    if (mode == 6) return {Replace.contains(p) && hasFiles ? TapAction::confirm : TapAction::none};
    if (mode == 3) return {Quality.contains(p) ? TapAction::quality : TapAction::none};
    const bool files = mode == 2 || mode == 5;
    if (files && !hasFiles) return {};
    if (files && Option.contains(p)) return {TapAction::toggle};
    if (files || mode == 1) {
        if (Prev.contains(p)) return {TapAction::previous};
        if (Next.contains(p)) return {TapAction::next};
    }
    if (mode >= 1 && mode <= 6 && Accept.contains(p)) return {TapAction::confirm};
    return {};
}
} // namespace pal4::switch_game
