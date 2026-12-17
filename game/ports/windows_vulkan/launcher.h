#pragma once
#include <filesystem>
#include <optional>
namespace pal4::sdl_game {
// A cancelled launcher returns no path. Paths name the original gamedata directory.
struct LauncherChoice { std::filesystem::path data; bool settings{}; };
std::optional<LauncherChoice> ShowWindowsLauncher(const std::filesystem::path& initial);
inline bool BypassWindowsLauncher(int argc) noexcept { return argc != 1; }
}
