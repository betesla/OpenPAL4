#pragma once

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pal4 {

// Initialize independent player storage. An existing mod save directory is
// authoritative, including intentionally empty slots. Import legacy slots
// and thumbnails only while creating the directory for the first time.
inline void PrepareNativeModStorage(const std::filesystem::path& game_root,
    const std::filesystem::path& mod_root, const std::string& import_id) {
    namespace fs = std::filesystem;
    if (!mod_root.is_absolute() || !fs::is_directory(mod_root) || fs::equivalent(mod_root, game_root))
        throw std::invalid_argument("PAL4_MOD_ROOT must be an existing absolute directory distinct from the game directory");
    if (!fs::is_regular_file(mod_root / "config.cfg"))
        throw std::runtime_error("PAL4_MOD_ROOT is missing its config.cfg");

    fs::create_directories(mod_root / "logs");
    const auto saves = mod_root / "save";
    const bool import_saves = !fs::is_directory(saves);
    const auto needs_seed = [&](const char* name) {
        return !fs::exists(mod_root / name) && fs::is_regular_file(game_root / name);
    };
    constexpr std::array settings{"pal4.set", "modern-gamepad.ini"};
    if (!import_saves && !needs_seed(settings[0]) && !needs_seed(settings[1])) return;
    const auto staging = mod_root / ("import-" + import_id);
    if (!fs::create_directory(staging))
        throw std::runtime_error("cannot stage original data inside PAL4_MOD_ROOT");
    struct RemoveStaging {
        const fs::path& directory;
        ~RemoveStaging() { std::error_code error; fs::remove_all(directory, error); }
    } cleanup{staging};
    const auto publish = [](const fs::path& from, const fs::path& to) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH))
            return std::error_code{};
        return std::error_code(static_cast<int>(GetLastError()), std::system_category());
    };

    for (const auto* name : settings) {
        if (!needs_seed(name)) continue;
        const auto temporary = staging / name;
        const auto destination = mod_root / name;
        fs::copy_file(game_root / name, temporary);
        const auto error = publish(temporary, destination);
        if (error && !fs::is_regular_file(destination))
            throw fs::filesystem_error("cannot publish original settings import", temporary, destination, error);
    }
    if (!import_saves) return;

    const auto staged_saves = staging / "save";
    fs::create_directory(staged_saves);
    for (int slot = 0; slot < 100; ++slot) {
        for (const auto* extension : {".dat", ".png"}) {
            const auto name = std::to_string(slot) + extension;
            const auto source = game_root / "save" / name;
            if (fs::is_regular_file(source)) fs::copy_file(source, staged_saves / name);
        }
    }
    const auto error = publish(staged_saves, saves);
    if (error && !fs::is_directory(saves))
        throw fs::filesystem_error("cannot publish original save import", staged_saves, saves, error);
}

} // namespace pal4
