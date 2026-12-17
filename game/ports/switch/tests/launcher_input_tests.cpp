#include "../launch_policy.h"
#include "../launcher_tap.h"
#include <cassert>

using namespace pal4::switch_game;

int main() {
    constexpr auto id = "--pal4-dev-build=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    const char *args[] = {playerPath, id, "--load-slot", "90"};
    assert(ShowLauncher(0, nullptr));
    assert(ShowLauncher(1, args));
    assert(ShowLauncher(2, args)); // old P4Dev Play
    assert(!ShowLauncher(4, args));
    const char *direct[] = {playerPath, "--no-shadows"};
    assert(!ShowLauncher(2, direct));

    TapGesture g;
    assert(!g.sample(1, 1, 500, 145)); // held across transition
    assert(!g.sample(0));
    assert(!g.sample(1, 1, 700, 190));
    assert(!g.sample(1, 1, 708, 189));
    const auto once = g.sample(0);
    assert(once && once->x == 700 && once->y == 190);
    assert(!g.sample(0));
    for (const auto p : {Tap{-1, 0}, Tap{1280, 1}, Tap{0, 720}}) {
        assert(!g.sample(1, 2, p.x, p.y));
        assert(!g.sample(0));
    }
    assert(!g.sample(1, 2, 200, 200));
    assert(!g.sample(1, 2, 260, 200)); // swipe
    assert(!g.sample(1, 2, 200, 200));
    assert(!g.sample(0));
    assert(!g.sample(1, 2, 200, 200));
    assert(!g.sample(2));
    assert(!g.sample(1, 2, 200, 200));
    assert(!g.sample(0));
    assert(!g.sample(1, 2, 200, 200));
    assert(!g.sample(1, 3, 200, 200));
    assert(!g.sample(0));

    for (int i = 0; i < 6; ++i) {
        const auto box = MenuRow(i);
        const auto hit = LauncherTap({box.x+2, box.y+30}, 0, false, false);
        assert(hit.action == TapAction::confirm && hit.row == i);
        assert(LauncherTap({box.x, box.y+box.h}, 0, false, false).action == TapAction::none);
        assert(LauncherTap({box.x, box.y}, 0, true, false).action == TapAction::none);
    }
    for (const int page : {2,5}) {
        assert(LauncherTap({115,275}, page, false, true).action == TapAction::toggle);
        assert(LauncherTap({115,275}, page, false, false).action == TapAction::none);
        assert(LauncherTap({115,670}, page, false, false).action == TapAction::none);
        assert(LauncherTap({115,670}, page, false, true).action == TapAction::confirm);
        assert(LauncherTap({415,670}, page, false, true).action == TapAction::previous);
        assert(LauncherTap({715,670}, page, false, true).action == TapAction::next);
    }
    // A double tap on Import cannot confirm destructive overwrite.
    assert(LauncherTap({115,670}, 6, false, true).action == TapAction::none);
    assert(LauncherTap({425,670}, 6, false, true).action == TapAction::confirm);
    assert(LauncherTap({115,220}, 3, false, false).action == TapAction::quality);
    assert(LauncherTap({115,670}, 4, false, false).action == TapAction::confirm);
    assert(LauncherTap({115,670}, 1, false, false).action == TapAction::confirm);
    assert(LauncherTap({1000,670}, 0, true, false).action == TapAction::back);
    for (int i=1; i<=6; ++i)
        assert(LauncherTap({1000,670}, i, false, false).action == TapAction::back);
}
