#include "player_host.h"
#ifdef PAL4_MOD_COMBAT
#include "core/combat/physical_provider.h"
#include "app/mods/mod_runtime.h"
#include "core/session/chapter_initializer.h"
#include "app/mods/dev_frame.h"
#include "app/mods/content_provider.h"
#include "app/mods/manager_bridge.h"
#include "app/mods/story_rules.h"
#include "app/mods/economy_rules.h"
#include "app/mods/world/view.h"
#include "core/extensions/actors/actors.h"
#endif
#include "launcher/ports/windows/launcher.h"
#include "launcher/ports/windows/crash.h"

#include <SDL.h>
#include <windows.h>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {
class WindowsVulkanPlayerHost final : public PlayerHost {
public:
    std::optional<std::filesystem::path> selectedData;
    bool openSettings{};
#ifdef PAL4_MOD_COMBAT
    // The private engine launcher explicitly requests normal interactive play.
    // ParseOptions still records this flag to exclude test-only drivers.
    bool AcceptArgument(std::string_view arg) const override { return arg=="--play"; }
#endif
    bool OpenTitleSettingsAtStartup() const override { return openSettings; }
    std::optional<std::string> ChooseInitialLanguage() override { return ChooseWindowsLanguage(); }
    void SyncLauncherLanguage(std::string_view code) override {
        if(selectedData) SaveWindowsLauncherLanguage(code);
    }
    PlayerStartupDefaults Defaults() const override {
        auto defaults=PlayerHost::Defaults();
        if(selectedData)defaults.data=*selectedData;
        return defaults;
    }
    std::optional<PlayerTestDisplay> SelectTestDisplay() const override {
        const char* flag=SDL_getenv("PAL4_TEST_DISPLAY");
        if (!flag || std::string_view(flag)!="1") return {};

        const int displays=SDL_GetNumVideoDisplays();
        if (displays<=0) throw std::runtime_error("cannot enumerate SDL test displays: "+std::string(SDL_GetError()));
        const auto is4k=[](const SDL_DisplayMode& mode){ return mode.w==3840 && mode.h==2160; };
        std::optional<PlayerTestDisplay> selected;
        for (int index=0;index<displays;++index) {
            SDL_DisplayMode desktop{};
            const bool desktop4k=SDL_GetDesktopDisplayMode(index,&desktop)==0 && is4k(desktop);
            if (!desktop4k && !selected) {
                const int modes=SDL_GetNumDisplayModes(index);
                for (int mode=0;mode<modes;++mode) {
                    SDL_DisplayMode available{};
                    if (SDL_GetDisplayMode(index,mode,&available)==0 && is4k(available)) {
                        const char* name=SDL_GetDisplayName(index);
                        selected=PlayerTestDisplay{index,name?name:"",desktop.w,desktop.h};
                        break;
                    }
                }
            }
            if (desktop4k) {
                const char* name=SDL_GetDisplayName(index);
                return PlayerTestDisplay{index,name?name:"",desktop.w,desktop.h};
            }
        }
        if (!selected) throw std::runtime_error("PAL4_TEST_DISPLAY=1 requires an SDL display supporting 3840x2160");
        return selected;
    }

    std::filesystem::path ShaderPath(std::string_view name) const override {
        const std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
        if (!base) throw std::runtime_error("cannot locate Vulkan player shaders");
        return std::filesystem::path(base.get()) / name;
    }

    void PrepareSaveRoot(const std::filesystem::path& root, const std::filesystem::path& installed) const override {
        PlayerHost::PrepareSaveRoot(root, installed);
        for (const auto* name : {"config.cfg", "pal4.set"}) {
            if (!std::filesystem::exists(root / name) && std::filesystem::exists(installed / name))
                std::filesystem::copy_file(installed / name, root / name, std::filesystem::copy_options::skip_existing);
        }
    }
};
} // namespace

int RunPlayerHost(int argc, char** argv, RunPlayer run) {
    // Set awareness before the launcher, first-run dialog or SDL creates an HWND.
    using SetAwareness = BOOL (WINAPI*)(HANDLE);
    const auto setAwareness = reinterpret_cast<SetAwareness>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext"));
    if(!setAwareness || !setAwareness(reinterpret_cast<HANDLE>(INT_PTR(-4))))
        SetProcessDPIAware();
    WindowsVulkanPlayerHost host;
    try {
#ifdef PAL4_MOD_COMBAT
        if(mods::HealthProbe(argc,argv))return 0;
        if(argc>=2 && std::string_view(argv[1])=="--world")return mods::WorldView(argc,argv,host);
        if(argc==3 && std::string_view(argv[1])=="--replay-story-rules") {
            auto lease=mods::AcquireModRuntime();
            std::cout<<mods::ReplayStoryRules(std::filesystem::path(argv[2])/"script.cpk")<<std::endl;
            return 0;
        }
        if(argc==3 && std::string_view(argv[1])=="--replay-economy-rules") {
            auto lease=mods::AcquireModRuntime();
            std::cout<<mods::ReplayEconomyRules(std::filesystem::path(argv[2]))<<std::endl;
            return 0;
        }
#endif
        if(!BypassWindowsLauncher(argc)) {
            auto selected=ShowWindowsLauncher(host.Defaults().data);
            if(!selected)return 0;
            host.openSettings=selected->settings;
            host.selectedData=std::move(selected->data);
        }
#ifdef PAL4_MOD_COMBAT
        // Reject a missing base before entering the game. At battle Start
        // the world and roster already require an ordered Leave sequence.
        std::shared_ptr<void> runtime;
        if (argc != 2 || std::string_view(argv[1]) != "--version")
            runtime = mods::AcquireModRuntime();
        auto actorLease = runtime ? actors::Mount(mods::GetContent("actors/wardrobe")) : nullptr;
        std::unique_ptr<portable::ChapterInitializer> chapter;
        if(runtime) chapter=std::make_unique<portable::ChapterInitializer>([](portable::ScriptStack& stack,const std::string& data){
            if(!mods::InstallStoryRules(stack,std::filesystem::path(data)/"script.cpk"))
                throw std::runtime_error("Missing signed initial story policy");
        });
#endif
        // Only interactive sessions feed the launcher's pending-report queue.
        windows::CrashCapture capture(host.selectedData.has_value(), PAL4_LAUNCHER_VERSION);
        int result = run(argc, argv, host);
#ifdef PAL4_MOD_COMBAT
        while (!result && mods::preview::TakeReset())
            result = run(argc, argv, host);
#endif
        if (result == 4) // SDL Run caught a fatal runtime exception.
            capture.RuntimeFailure();
        return result;
    } catch (const std::exception& error) {
        std::cerr << "PAL4: " << error.what() << '\n';
        return 1;
    }
}

} // namespace pal4::sdl_game
