#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_logo_console.h"
#include "../../render/vulkan/vulkan_logo_waits.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "core/effects/render_backend.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
struct Waits final : INativeScriptHandlerWaitRuntime {
    float elapsed{};
    bool Tick(float delta) override { elapsed += delta; return true; }
};
}

int main(int argc, char** argv) try {
    Check(argc == 6, "usage: pal4-vulkan-logo-console-waits-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    Waits handlers;
    const ScriptToken expected{11u, 22u};
    std::size_t completions = 0u;
    VulkanLogoWaits waits({1u, [&](float elapsed, INativeScriptHandlerWaitRuntime& owner) {
        Check(&owner == &handlers, "Logo dispatched a foreign wait handler");
        Check(owner.Tick(elapsed), "Logo wait handler failed");
    }}, handlers, [&](ScriptToken token) {
        if (token != expected || completions) return false;
        ++completions;
        return true;
    });
    waits.Advance(.25);
    waits.Advance(.125);
    waits.CompleteScreen(expected);
    bool rejected = false;
    try { waits.CompleteScreen(expected); } catch (const std::logic_error&) { rejected = true; }
    Check(handlers.elapsed == .375f && completions == 1u && rejected, "Logo wait dispatch or stale token validation failed");

    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    auto graphics = pal4::sdl_game::CreateVulkanGraphicsContext("Vulkan Logo console", 320, 240, SDL_WINDOW_HIDDEN);
    ChapterHost chapter;
    chapter.game_data = argv[1];
    SdlPlayerPlatform platform(graphics->Window(), argv[2], argv[3], argv[4], argv[5],
        [&chapter](std::string_view member) { return ReadUiMember(chapter, member); });
    PalConsoleState state;
    (void)PalConsole::InitializeRectangles(state, 800, 600);
    VulkanLogoConsole console(state, platform.UiContext(), platform.UiFrames());
    auto& host = platform.NativeHost();
    auto& device = platform.Backend().device();
    GpuTestReadback readback(host);
    readback.Allocate();
    std::string error;
    const auto draw = [&] {
        Check(device.beginFrame({0, 0, 0, 255}, error), error);
        console.Render(1u);
        Check(device.endFrame(error), error);
        readback.Record();
        Check(device.present(error), error);
        host.WaitIdle();
        return readback.ReadRgb();
    };
    const auto hidden = draw();
    state.WriteDword(0u, 1u);
    const auto background = draw();
    const std::string prompt = "> console";
    std::copy(prompt.begin(), prompt.end(), state.Bytes().begin() + 0x2c);
    const auto text = draw();
    Check(background != hidden, "original console rectangle produced no pixels");
    Check(text != background, "original console prompt produced no glyphs");
    state.WriteDword(0u, 0u);
    Check(draw() == hidden, "closed console did not retire its drawing");
    std::cout << "Logo console and waits contract passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
