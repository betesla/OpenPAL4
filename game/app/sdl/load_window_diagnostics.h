#pragma once
#include "chapter_main_menu_ui.h"
#include "core/base/diagnostic_snapshots.h"
#include <sstream>

namespace pal4::sdl_game {
// Serialize a snapshot copied on the game thread. The network worker never
// touches CEGUI or re-enumerates the save directory.
inline std::string LoadWindowReport(const std::filesystem::path& game_root,
                                    const MainMenuLoadSnapshot& view) {
    using portable::JsonText;
    std::ostringstream out;
    out << "{\"schema\":1,\"visible\":" << (view.visible ? "true" : "false")
        << ",\"save_directory\":" << JsonText((game_root / "save").generic_string())
        << ",\"page\":" << view.page << ",\"rows\":[";
    bool first = true;
    for (const auto& row : view.rows) {
        if (!first) out << ',';
        first = false;
        out << "{\"slot\":" << row.slot << ",\"header_readable\":"
            << (row.header ? "true" : "false") << ",\"error\":" << JsonText(row.error) << '}';
    }
    return out.str() + "]}";
}
}
