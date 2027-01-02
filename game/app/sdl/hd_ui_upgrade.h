#pragma once
#include <filesystem>

namespace pal4::sdl_game {
// Called only for default UI paths, never for --rmlui-data or MOD overrides.
// An absent, untrusted or incomplete update leaves the selected UI untouched.
std::filesystem::path SelectHdUi(const std::filesystem::path& gameRoot,
                                 const std::filesystem::path& installed);
}
