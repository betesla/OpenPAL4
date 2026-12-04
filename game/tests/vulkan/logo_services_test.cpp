#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_logo_services.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "core/effects/render_backend.h"
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

struct ScriptBoundary final : IScriptContextServices {
    ScriptResponse Invoke(const ScriptRequest&) override {
        throw std::logic_error("unexpected Logo script command");
    }
};
}

int main(int argc, char** argv) try {
    Check(argc == 6, "usage: pal4-vulkan-logo-services-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    auto graphics = pal4::sdl_game::CreateVulkanGraphicsContext("Vulkan Logo services", 320, 240, SDL_WINDOW_HIDDEN);
    ChapterHost chapter;
    chapter.game_data = argv[1];
    SdlPlayerPlatform platform(graphics->Window(), argv[2], argv[3], argv[4], argv[5],
        [&chapter](std::string_view member) { return ReadUiMember(chapter, member); });

    std::vector<ScriptToken> completed;
    std::vector<bool> uiEvents;
    double waited = 0.0;
    std::uint32_t movieFrame = 0, consoleFrame = 0;
    ScriptBoundary script;
    VulkanLogoApplicationServices services(platform.UiContext(), platform.UiFrames(), script, {
        [&](double dt) { waited += dt; }, [&](ScriptToken token) { completed.push_back(token); },
        [&] { return movieFrame > 0; }, [&](std::uint32_t frame) { movieFrame = frame; },
        [&](std::uint32_t frame) { consoleFrame = frame; }, [&](bool visible) { uiEvents.push_back(visible); }
    });
    const auto bound = services.Bind();
    bound.processWaits(.25);
    bound.publishUiEvent(pal4::LogoState::kOpenUIEvent, 1u, 0u);
    bound.publishUiEvent(pal4::LogoState::kCloseUIEvent, 0u, 0u);
    Check(!bound.moviePlaying(), "Logo movie visibility forwarding");
    bound.drawMovie(3u);
    bound.drawConsole(4u);
    Check(waited == .25 && uiEvents == std::vector<bool>{true, false} && bound.moviePlaying() &&
          movieFrame == 3u && consoleFrame == 4u, "Logo services did not dispatch to their owners");

    const ScriptToken token{1u, 2u};
    const ScriptCall fadeOut{293, 0, {1.f, true, true}};
    Check(services.Screen().Invoke({token, fadeOut}).suspend, "Logo fade did not register its exact script waiter");
    bound.advanceScreenEffect(.5f);
    Check(completed.empty(), "Logo fade completed early");
    auto& host = platform.NativeHost();
    auto& device = platform.Backend().device();
    GpuTestReadback readback(host);
    readback.Allocate();
    std::string error;
    const auto draw = [&](bool version) {
        Check(device.beginFrame({0, 0, 0, 255}, error), error);
        bound.drawScreenEffect(1u);
        if (version) bound.drawVersion("PAL4 v1.1", 20, 520, 200, 20, 1u, 0xffefefefu, 16u);
        Check(device.endFrame(error), error);
        readback.Record();
        Check(device.present(error), error);
        host.WaitIdle();
        return readback.ReadRgb();
    };
    const auto halfFade = draw(false);
    const auto withVersion = draw(true);
    Check(halfFade.size() > 3u && halfFade[0] >= 124u && halfFade[0] <= 132u &&
          halfFade[0] == halfFade[1] && halfFade[1] == halfFade[2], "Logo half-fade GPU color");
    Check(withVersion != halfFade, "Logo original version text produced no pixels");
    bound.advanceScreenEffect(.5f);
    Check(completed == std::vector<ScriptToken>{token}, "Logo fade completed the wrong script waiter");
    std::cout << "Logo screen and version GPU contract passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
