#include "../../app/sdl/player_host.h"
#include "dev_control.h"
#include "vulkan_shader_paths.h"

#include <switch.h>

#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace pal4::sdl_game {
namespace {

constexpr auto logRoot = "sdmc:/switch/pal4-vulkan/logs";

class SwitchPlayerHost final : public PlayerHost {
public:
    SwitchPlayerHost(pal4::dev::Control* control, bool validArtifact)
        : control_(control), validArtifact_(validArtifact) {}

    PlayerStartupDefaults Defaults() const override {
        return {"sdmc:/switch/pal4-test/PAL4/gamedata", logRoot,
                "sdmc:/switch/pal4-vulkan", "sdmc:/switch/pal4-test/PAL4/ui/rmlui", 1280, 720, true, "hos"};
    }

    bool AcceptArgument(std::string_view argument) const override {
        if (!argument.starts_with("--pal4-dev-build=")) return false;
        if (!validArtifact_) throw std::invalid_argument("invalid development artifact identity");
        return true;
    }

    std::filesystem::path ResolvePath(const std::filesystem::path& path) const override {
        // libnx device prefixes are outside std::filesystem's POSIX root model.
        return path;
    }

    std::filesystem::path ShaderPath(std::string_view name) const override {
        return pal4::switch_game::VulkanShaderPath(name);
    }

    bool NeedsSdlVideo() const override { return false; }

    bool Poll(std::ostream& trace) override {
        if (!appletMainLoop()) return false;
        if (control_ && control_->ReturnRequested()) {
            trace << "development launcher return requested" << std::endl;
            return false;
        }
        return true;
    }

    void PresentedTitle(std::ostream& trace) override {
        if (!control_ || titlePresented_) return;
        control_->SetReady(true);
        titlePresented_ = true;
        trace << "development control ready: main menu presented" << std::endl;
    }

    void PresentedScene(std::string_view world, std::string_view scene, int story,
                        bool controllerEnabled, std::ostream& trace) override {
        if (world == world_ && scene == scene_) return;
        world_ = world;
        scene_ = scene;
        if (control_) control_->SetReady(true);
        trace << "Switch Vulkan scene presented scene=" << world << '/' << scene << " story=" << story
              << " controller_enabled=" << (controllerEnabled ? 1 : 0) << std::endl;
    }

private:
    pal4::dev::Control* control_;
    bool validArtifact_;
    bool titlePresented_ = false;
    std::string world_;
    std::string scene_;
};

} // namespace

int RunPlayerHost(int argc, char** argv, RunPlayer run) {
    (void)fsdevMountSdmc();
    const auto romfsResult = romfsInit();
    if (auto* log = std::fopen("sdmc:/switch/pal4-vulkan/boot.log", "w")) {
        std::fprintf(log, "main entered, RomFS result=%08x\n", romfsResult);
        std::fclose(log);
    }
    if (R_FAILED(romfsResult)) {
        std::cerr << "PAL4: cannot mount shader RomFS\n";
        return 1;
    }
    struct RomfsGuard { ~RomfsGuard() { romfsExit(); } } romfs;

    const bool network = R_SUCCEEDED(socketInitializeDefault());
    if (network && __nxlink_host.s_addr) nxlinkStdio();
    const auto artifact = pal4::dev::ArtifactArgument(argc, argv);
    std::error_code launcherError;
    const bool handoff = envHasNextLoad() && std::filesystem::exists(pal4::dev::launcher_path, launcherError)
        && !launcherError;
    auto control = network ? std::make_unique<pal4::dev::Control>("pal4", PAL4_TEST_VERSION, handoff, artifact)
                           : nullptr;
    int result = 1;
    try {
        SwitchPlayerHost host(control.get(), !artifact.empty());
        result = run(argc, argv, host);
    } catch (const std::exception& error) {
        std::cerr << "PAL4: " << error.what() << '\n';
        try {
            std::filesystem::create_directories(logRoot);
            std::ofstream out(std::filesystem::path(logRoot) / "startup-error.log", std::ios::trunc);
            if (out) out << "PAL4 startup failure: " << error.what() << '\n';
        } catch (...) {}
    }
    if (control) control->SetReady(false);
    const bool returnToLauncher = handoff && ((control && control->ReturnRequested()) || !artifact.empty());
    control.reset();
    if (network) socketExit();
    if (returnToLauncher && R_FAILED(envSetNextLoad(pal4::dev::launcher_path, pal4::dev::launcher_path))) {
        std::cerr << "PAL4: development launcher handoff failed\n";
        return 1;
    }
    return result;
}

} // namespace pal4::sdl_game
