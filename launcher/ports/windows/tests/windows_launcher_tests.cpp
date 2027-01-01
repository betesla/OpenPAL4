#include "launcher/ports/windows/launcher.h"
#include "launcher/ports/windows/jobs.h"
#include "launcher/ports/windows/crash.h"
#include "launcher/ports/windows/paint.h"
#ifdef PAL4_MOD_COMBAT
#include "launcher/ports/windows/mod_manager.h"
#endif
#include "theme_profile.h"
#include <fstream>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace pal4::sdl_game;
using namespace pal4::sdl_game::windows;

#ifdef PAL4_MOD_COMBAT
void TestModManager(const fs::path &root) {
    using namespace pal4::launcher::windows;
    constexpr auto first = ManagerFooter(About);
    constexpr auto help = ManagerFooter(Help);
    constexpr auto mods = ManagerFooter(ModManager);
    constexpr auto last = ManagerFooter(Exit);
    static_assert(first.x == ui::footer(0).x && first.x + first.w + ui::footerGap == help.x);
    static_assert(help.x + help.w + ui::footerGap == mods.x && mods.x + mods.w + ui::footerGap == last.x);
    static_assert(last.x + last.w == ui::footer(2).x + ui::footer(2).w && mods.y == ui::footerBase.y);

    const auto trusted = root / L"本地 MOD 管理器.exe";
    const auto other = root / "other.exe";
    fs::create_directory(root / "folder.exe");
    std::ofstream(root / "script.cmd").put('1');
    std::ofstream(trusted).put('1');
    std::ofstream(other).put('1');
    for (const auto &path : {fs::path{}, trusted.filename(), root / "missing.exe", root / "folder.exe",
                             root / "script.cmd", fs::path(trusted.native() + L" --inject")})
        if (!ValidateManagerPath(path).empty())
            throw std::runtime_error("untrusted manager path accepted");
    if (!SetEnvironmentVariableW(L"PAL4_MANAGER_EXE", trusted.c_str()) ||
        ConfiguredManager() != fs::canonical(trusted) ||
        !SetEnvironmentVariableW(L"PAL4_MANAGER_EXE", other.c_str()))
        throw std::runtime_error("manager host capture failed");
    unsigned attempts = 0;
    const auto inspect = [&](LPCWSTR app, LPWSTR command, LPSECURITY_ATTRIBUTES process,
                             LPSECURITY_ATTRIBUTES thread, BOOL inherit, DWORD flags, LPVOID environment,
                             LPCWSTR cwd, LPSTARTUPINFOW startup, LPPROCESS_INFORMATION) {
        ++attempts;
        const auto expected = fs::canonical(trusted);
        if (fs::path(app) != expected || command != L"\"" + expected.native() + L"\"" || process || thread ||
            inherit || flags || environment || fs::path(cwd) != expected.parent_path() ||
            startup->cb != sizeof(*startup))
            throw std::runtime_error("unsafe manager launch request");
        return FALSE; // inspect the system call without ever executing the fixture
    };
    if (OpenManagerUsing(inspect) || attempts != 1)
        throw std::runtime_error("manager launch failure not propagated");
    bool dispatched = false;
    const auto play = [&](LPCWSTR app, LPWSTR command, auto, auto, BOOL inherit, DWORD flags,
                          auto env, LPCWSTR cwd, auto, auto) {
        const auto expected = fs::canonical(trusted);
        if (fs::path(app) != expected || inherit || flags || env || fs::path(cwd) != expected.parent_path() ||
            command != L"\"" + expected.native() + L"\" --managed-play --data \"" + fs::canonical(root).native() + L"\"")
            throw std::runtime_error("unverified launcher handoff");
        dispatched = true;
        return FALSE;
    };
    if (OpenManagerUsing(play, L"..") || dispatched || OpenManagerUsing(play, fs::absolute(root)) || !dispatched)
        throw std::runtime_error("expected exactly one managed launch attempt");
    fs::remove(trusted);
    if (OpenManagerUsing(inspect) || attempts != 1)
        throw std::runtime_error("missing manager launched or environment re-read");
    SetEnvironmentVariableW(L"PAL4_MANAGER_EXE", nullptr);
    fs::remove(other);
    fs::remove(root / "script.cmd");
    fs::remove(root / "folder.exe");
}
#endif

void TestThemePreferences() {
    tests::ThemeProfile fixture;
    auto preferences = fixture.Preferences();
    View view;
    if (preferences.Load() != 0 || !preferences.SystemLight() || &view.Colors() != &ui::lightPalette)
        throw std::runtime_error("unexpected initial appearance");
    fixture.SetSystemLight(2);
    if (preferences.SystemLight())
        throw std::runtime_error("invalid system setting did not fall back to dark");
    const wchar_t invalid[] = L"1";
    if (RegSetKeyValueW(preferences.user, ThemePreferences::systemKey, L"AppsUseLightTheme", REG_SZ,
                        invalid, sizeof(invalid)) != ERROR_SUCCESS || preferences.SystemLight())
        throw std::runtime_error("incorrect registry type did not fall back to dark");
    ThemeWatch watch(preferences);
    for (const auto systemLight : {false, true}) {
        fixture.SetSystemLight(systemLight);
        if (!watch.Event() || WaitForSingleObject(watch.Event(), 1000) != WAIT_OBJECT_0)
            throw std::runtime_error("no theme change event");
        watch.Arm();
        view.systemLight = preferences.SystemLight();
        if (view.systemLight != systemLight)
            throw std::runtime_error("system theme not loaded");
        for (const auto intended : {1, 2, 0}) {
            view.theme = ui::nextTheme(view.theme);
            const bool light = intended == 0 ? systemLight : intended == 1;
            if (view.theme != intended || !preferences.Save(view.theme) ||
                fixture.Preferences().Load() != intended || preferences.SystemLight() != systemLight ||
                &view.Colors() != (light ? &ui::lightPalette : &ui::darkPalette))
                throw std::runtime_error("theme cycle, palette or preference isolation failed");
        }
    }
    if (preferences.Save(3) || preferences.Save(-1) || preferences.Load() != 0)
        throw std::runtime_error("invalid preference saved");
}

int main() {
    TestThemePreferences();
    const std::wstring repo = L"test/OpenPAL4", host = L"raw.giteeusercontent.com";
    const auto path = ManifestPath(repo);
    if (path != L"/test/OpenPAL4/raw/updates/windows.json" || !TrustedManifestRedirect(repo, host, path) ||
        TrustedManifestRedirect(repo, L"example.com", path) ||
        TrustedManifestRedirect(repo, host, L"/test/OpenPAL4/raw/updates/ios.json") ||
        TrustedManifestRedirect(repo, host, ManifestPath(L"other/OpenPAL4")))
        throw std::runtime_error("Windows update manifest must stay on its repository and channel");
    const auto about = AboutHeading("9.8.7", "1.2.3", "2026-12-23", "deadbeef");
    if (PlatformVersion("1.2.3") != "Windows(1.2.3)" || about.find("核心 9.8.7") == std::string::npos ||
        about.find("Windows(1.2.3)") == std::string::npos)
        throw std::runtime_error("Windows and core versions must remain independent");
    if (BypassWindowsLauncher(1))
        throw std::runtime_error("normal launch bypassed");
    if (!BypassWindowsLauncher(2))
        throw std::runtime_error("command launch opened UI");
    const auto root =
        fs::temp_directory_path() / ("openpal4-contract-" + std::to_string(GetCurrentProcessId()));
    if (!fs::create_directory(root))
        throw std::runtime_error("cannot isolate contract");
#ifdef PAL4_MOD_COMBAT
    TestModManager(root);
#endif
    if (MissingWindowsData(root) != L"PALActor.cpk、script.cpk")
        throw std::runtime_error("missing data");
    std::ofstream(root / "PALActor.cpk").put('1');
    if (MissingWindowsData(root) != L"script.cpk")
        throw std::runtime_error("one missing file");
    std::ofstream(root / "script.cpk").put('1');
    if (!MissingWindowsData(root).empty())
        throw std::runtime_error("ready data");
    {
        CrashCapture off(false, "1.2.3", root);
        off.RuntimeFailure();
        if (FindCrash(root))
            throw std::runtime_error("command line created pending report");
    }
    {
        CrashCapture on(true, "1.2.3", root);
        if (FindCrash(root))
            throw std::runtime_error("normal session created report");
        on.RuntimeFailure();
        on.RuntimeFailure();
    }
    const auto report = FindCrash(root);
    if (!report || report->body.find("\"platform\":\"windows\"") == std::string::npos ||
        report->body.find("1.2.3") == std::string::npos || Acknowledge(*report, "{\"reportId\":\"wrong\"}"))
        throw std::runtime_error("invalid report or receipt accepted");
    const auto retry = FindCrash(root);
    if (!retry || retry->body != report->body ||
        !Acknowledge(*retry, "{\"reportId\":\"" + retry->id + "\"}") || FindCrash(root))
        throw std::runtime_error("report retry or acknowledgement failed");
    fs::remove(root / "PALActor.cpk");
    fs::remove(root / "script.cpk");
    fs::remove(root);
}
