#include "update_install.h"
#include <windows.h>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

namespace pal4::sdl_game::windows {
namespace {
namespace fs = std::filesystem;
struct EnvironmentOrder {
    bool operator()(const std::wstring &a, const std::wstring &b) const {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    }
};

// Keep paths and manifest fields out of the script and the command line. Never
// change the launcher's own environment or pass on an inherited test switch.
std::wstring InstallEnvironment(const fs::path &zip, const launcher::UpdateManifest &manifest,
                                const fs::path &exe, DWORD pid) {
    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> block(GetEnvironmentStringsW(),
                                                                    FreeEnvironmentStringsW);
    if (!block)
        throw std::runtime_error("无法读取更新环境");
    std::map<std::wstring, std::wstring, EnvironmentOrder> vars;
    for (auto entry = block.get(); *entry; entry += wcslen(entry) + 1) {
        const auto separator = wcschr(entry + 1, L'=');
        if (separator && _wcsnicmp(entry, L"OPENPAL4_UPDATE_", 16) != 0)
            vars.emplace(std::wstring(entry, separator - entry), separator + 1);
    }
    vars[L"OPENPAL4_UPDATE_ZIP"] = zip.native();
    vars[L"OPENPAL4_UPDATE_SHA256"] = std::wstring(manifest.sha256.begin(), manifest.sha256.end());
    vars[L"OPENPAL4_UPDATE_SIZE"] = std::to_wstring(manifest.size);
    vars[L"OPENPAL4_UPDATE_EXE"] = exe.native();
    vars[L"OPENPAL4_UPDATE_PID"] = std::to_wstring(pid);
#ifdef PAL4_INSTALL_TEST_DRIVER
    vars[L"OPENPAL4_UPDATE_TEST"] = L"1";
#endif
    std::wstring result;
    for (const auto &[key, value] : vars) {
        result += key + L"=" + value;
        result.push_back(0);
    }
    return result;
}

HANDLE LaunchInstaller(const fs::path &zip, const launcher::UpdateManifest &manifest,
                       const fs::path &exe, DWORD pid) {
    wchar_t system[MAX_PATH];
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        throw std::runtime_error("找不到系统目录");
    const auto shell = fs::path(system) / L"WindowsPowerShell/v1.0/powershell.exe";
    // The script is compiled into the launcher, never loaded from the download.
    static constexpr wchar_t script[] =
#include "install_update.inc"
        ;
    std::wstring command = L"\"powershell.exe\" -NoLogo -NoProfile -NonInteractive -Command \"";
    for (const auto c : std::wstring_view(script)) {
        if (c == L'"')
            command += L'\\';
        command += c;
    }
    command += L'"';
    auto env = InstallEnvironment(zip, manifest, exe, pid);
    STARTUPINFOW startup{sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(shell.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, env.data(), system, &startup, &process))
        throw std::runtime_error("无法启动 Windows PowerShell 更新程序");
    CloseHandle(process.hThread);
    return process.hProcess;
}
} // namespace

void StartUpdateInstall(const fs::path &zip, const launcher::UpdateManifest &manifest) {
    std::wstring path(32768, 0);
    const auto n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!n || n >= path.size())
        throw std::runtime_error("无法定位启动器");
    path.resize(n);
    if (_wcsicmp(fs::path(path).filename().c_str(), L"pal4-windows-vulkan.exe") != 0)
        throw std::runtime_error("启动器已改名，请手动安装");
    CloseHandle(LaunchInstaller(zip, manifest, path, GetCurrentProcessId()));
}
#ifdef PAL4_INSTALL_TEST_DRIVER
int RunInstallTest(const fs::path &zip, const launcher::UpdateManifest &manifest, const fs::path &exe,
                   DWORD pid) {
    auto child = LaunchInstaller(zip, manifest, exe, pid ? pid : 0x7fffffff);
    WaitForSingleObject(child, INFINITE);
    DWORD result = 1;
    GetExitCodeProcess(child, &result);
    CloseHandle(child);
    return int(result);
}
#endif
} // namespace pal4::sdl_game::windows
