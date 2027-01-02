#pragma once
#include <filesystem>
#include <stdexcept>

namespace pal4::switch_game {
// libnx rename rejects occupied targets. Keep the old file recoverable if
// publication fails or the user powers off between the two SD moves.
inline std::filesystem::path SettingsBackup(std::filesystem::path path) {
    path += ".prev";
    return path;
}
inline std::filesystem::path ReadSettingsPath(const std::filesystem::path& path) {
    std::error_code ec;
    if (std::filesystem::exists(path,ec) || ec) return path;
    return SettingsBackup(path);
}
inline void CommitSettings(const std::filesystem::path& temp,const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    const auto backup = SettingsBackup(path);
    const bool replace = fs::exists(path);
    if (replace) {
        if (!fs::is_regular_file(path)) throw std::runtime_error("invalid settings file");
        if (fs::is_regular_file(backup)) fs::remove(backup);
        fs::rename(path,backup);
    }
    try { fs::rename(temp,path); }
    catch (...) {
        std::error_code ignored;
        if (replace) fs::rename(backup,path,ignored);
        throw;
    }
    std::error_code ignored;
    if (fs::is_regular_file(backup,ignored)) fs::remove(backup,ignored);
}
}
