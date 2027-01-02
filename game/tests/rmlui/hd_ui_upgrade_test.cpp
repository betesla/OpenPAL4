#include "../../app/sdl/hd_ui_upgrade.h"
#include "hd_ui_pin.h"
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const auto root = std::filesystem::absolute(argv[1]);
    const auto old = root / "mods/openpal4/gamedatas/ui";
    const auto actual = pal4::sdl_game::SelectHdUi(root, old);
    const auto expected = std::string_view(argv[2]) == "old" ? old :
        old.parent_path() / ("ui-hd-" + std::string(pal4::sdl_game::hd_pin::version));
    std::cout << actual << '\n';
    return actual == expected ? 0 : 1;
}
