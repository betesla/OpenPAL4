#pragma once

#include <windows.h>
#include <filesystem>
#include <string>

namespace pal4::launcher::windows {

// The local host chooses the executable, never a package, profile or save.
// Reject relative paths, shell command lines, links and non-files.
inline std::filesystem::path ValidateManagerPath(const std::filesystem::path &path) {
    namespace fs = std::filesystem;
    if (path.empty() || !path.is_absolute() || path.extension() != L".exe")
        return {};
    std::error_code error;
    if (!fs::is_regular_file(fs::symlink_status(path, error)) || error)
        return {};
    auto resolved = fs::canonical(path, error);
    if (error || resolved.extension() != L".exe")
        return {};
    return resolved;
}

inline const std::filesystem::path &ConfiguredManager() {
    // One process-wide choice shared by the launcher and the settings page.
    static const auto manager = []() -> std::filesystem::path {
        constexpr auto key = L"PAL4_MANAGER_EXE";
        const DWORD size = GetEnvironmentVariableW(key, nullptr, 0);
        if (!size)
            return {};
        std::wstring value(size, L'\0');
        const auto written = GetEnvironmentVariableW(key, value.data(), size);
        if (!written || written >= size)
            return {};
        value.resize(written);
        return ValidateManagerPath(value);
    }();
    return manager;
}

template<class Create>
inline bool OpenManagerUsing(Create create, const std::filesystem::path& playData = {}, bool managed = false) {
    const auto &exe = ConfiguredManager();
    if (exe.empty() || ValidateManagerPath(exe) != exe)
        return false;
    // No shell, inherited handles, package arguments or executable chosen by
    // a profile. Only the launcher can hand off its validated data directory.
    std::wstring command = L"\"" + exe.native() + L"\"";
    if (managed || !playData.empty()) command += L" --managed-play";
    if (!playData.empty()) {
        std::error_code ec;
        if (!playData.is_absolute() || playData.native().find(L'"') != std::wstring::npos ||
            !std::filesystem::is_directory(playData, ec) || ec)
            return false;
        const auto data = std::filesystem::canonical(playData, ec);
        if (ec) return false;
        auto text = data.native();
        // A closing quote after a Windows volume root requires a doubled slash.
        if (text.ends_with(L'\\')) text += L'\\';
        command += L" --data \"" + text + L"\"";
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!create(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                exe.parent_path().c_str(), &startup, &child))
        return false;
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return true;
}

inline bool OpenManager() { return OpenManagerUsing(CreateProcessW); }

} // namespace pal4::launcher::windows
