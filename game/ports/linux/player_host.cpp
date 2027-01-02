#include "player_host.h"
#include <SDL.h>
#include "lodepng.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace pal4::sdl_game {
namespace {
namespace fs = std::filesystem;
fs::path UserDir(const char* variable, const char* fallback) {
    if (const char* value = std::getenv(variable); value && *value && fs::path(value).is_absolute()) return value;
    if (const char* home = std::getenv("HOME"); home && *home) return fs::path(home) / fallback;
    throw std::runtime_error("HOME is not set and no absolute XDG directory is available");
}
class LinuxPlayerHost final : public PlayerHost {
public:
#ifndef PAL4_R36S
    void SetWindowIcon(SDL_Window* window) const override {
        // As with shaders, resolve against the executable, not the game data directory.
        const std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
        if (!base) return;
        size_t size{};
        const std::unique_ptr<void, decltype(&SDL_free)> png(
            SDL_LoadFile((fs::path(base.get()) / "openpal4.png").c_str(), &size), SDL_free);
        if (!png) return;
        unsigned width{}, height{};
        std::vector<unsigned char> rgba;
        if (lodepng::decode(rgba, width, height, static_cast<const unsigned char*>(png.get()), size)
            || width != 256 || height != 256) return;
        if (auto* icon = SDL_CreateRGBSurfaceWithFormatFrom(
                rgba.data(), width, height, 32, width * 4, SDL_PIXELFORMAT_RGBA32)) {
            SDL_SetWindowIcon(window, icon);
            SDL_FreeSurface(icon);
        }
    }
#endif
    bool OpenTitleSettingsAtStartup() const override {
        const auto* value = std::getenv("PAL4_LAUNCHER_SETTINGS");
        return value && std::string_view(value) == "1";
    }
    bool AcceptArgument(std::string_view arg) const override { return arg == "--play"; }
    PlayerStartupDefaults Defaults() const override {
        PlayerStartupDefaults result;
        result.saves = UserDir("XDG_DATA_HOME", ".local/share") / "pal4";
        result.logs = UserDir("XDG_STATE_HOME", ".local/state") / "pal4" / "logs";
        const auto imported = result.saves / "resources" / "gamedata";
        if (fs::is_directory(imported)) result.data = imported;
        return result;
    }
    fs::path ShaderPath(std::string_view name) const override {
#ifdef PAL4_R36S
        // The bundled ARM loader (not the game) owns /proc/self/exe.
        return fs::current_path() / name;
#endif
        const std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
        if (!base) throw std::runtime_error("cannot locate Vulkan player shaders");
        return fs::path(base.get()) / name;
    }
    void PrepareSaveRoot(const fs::path& root, const fs::path& installed) const override {
        PlayerHost::PrepareSaveRoot(root, installed);
        for (const auto* name : {"config.cfg", "pal4.set"})
            if (!fs::exists(root / name) && fs::exists(installed / name))
                fs::copy_file(installed / name, root / name, fs::copy_options::skip_existing);
    }
    std::optional<PlayerTestDisplay> SelectTestDisplay() const override {
        const char* flag = SDL_getenv("PAL4_TEST_DISPLAY");
        if (!flag || std::string_view(flag) != "1") return {};
        const int count = SDL_GetNumVideoDisplays();
        for (int i = 0; i < count; ++i) {
            SDL_DisplayMode mode{};
            if (SDL_GetCurrentDisplayMode(i, &mode) == 0 && mode.w == 3840 && mode.h == 2160) {
                const char* name = SDL_GetDisplayName(i);
                return PlayerTestDisplay{i, name ? name : "", mode.w, mode.h};
            }
        }
        throw std::runtime_error("PAL4_TEST_DISPLAY=1 requires a current 3840x2160 display");
    }
};
}
int RunPlayerHost(int argc, char** argv, RunPlayer run) {
    LinuxPlayerHost host;
    try { return run(argc, argv, host); }
    catch (const std::exception& error) { std::cerr << "PAL4: " << error.what() << '\n'; return 1; }
}
}
