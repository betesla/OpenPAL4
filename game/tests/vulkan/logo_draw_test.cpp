#include "gpu_test_readback.h"
#include "ui/rmlui/views/menu_views.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_logo_presentation.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "core/objects/collection_camera_bootstrap.h"
#include "core/objects/game_camera.h"
#include <algorithm>
#include <bit>
#include <cmath>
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
}

int main(int argc, char** argv) try {
    Check(argc == 6 || argc == 9, "usage: pal4-vulkan-logo-draw-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG [WIDTH HEIGHT BMP]");
    const int width = argc == 9 ? std::stoi(argv[6]) : 320;
    const int height = argc == 9 ? std::stoi(argv[7]) : 240;
    Check(width > 0 && height > 0, "invalid test dimensions");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    auto graphics = pal4::sdl_game::CreateVulkanGraphicsContext("Vulkan Logo readback", width, height, SDL_WINDOW_HIDDEN);
    const std::string gameData=argv[1];
    const auto reader=[gameData](std::string_view member){
        ChapterHost chapter;
        chapter.game_data=gameData;
        return ReadUiMember(chapter,member);
    };
    SdlPlayerPlatform platform(graphics->Window(), argv[2], argv[3], argv[4], argv[5],reader);
    auto& backend = platform.Backend();
    auto& device = backend.device();
    auto& host = platform.NativeHost();

    std::unique_ptr<VulkanLogoPresentation> logo;
    {
        ChapterHost chapter;
        chapter.game_data = argv[1];
        logo = std::make_unique<VulkanLogoPresentation>(chapter.game_data, backend,reader);
    }

    // The original Collection UiCamera and its CPU particle projection must
    // share the same horizontal view direction as the Vulkan world projection.
    GameCameraSystem expectedCamera{{5.f,45000.f,.5f}};
    using Bootstrap=pal4::CollectionCameraBootstrap;
    expectedCamera.SetCollision(false);
    expectedCamera.SetParameters(0,
        {std::bit_cast<float>(Bootstrap::kLookAtBits[0]),std::bit_cast<float>(Bootstrap::kLookAtBits[1]),std::bit_cast<float>(Bootstrap::kLookAtBits[2])},
        {std::bit_cast<float>(Bootstrap::kFirstAngleBits),std::bit_cast<float>(Bootstrap::kSecondAngleBits),0.f},
        std::bit_cast<float>(Bootstrap::kDistanceBits));
    Scene emptyWorld;expectedCamera.Update(0.f,emptyWorld);
    logo->PrepareFrame();
    const auto area = ProjectionViewport(device).extent;
    Check(area.width == unsigned(width) && area.height == unsigned(height), "wrong output extent");
    const auto actual=CurrentViewProjection(device),expected=expectedCamera.Matrix(800.f/600.f);
    const float scale=std::min(width/800.f,height/600.f);
    for(const auto i:{0u,4u,8u,12u}) {
        Check(std::abs(actual[i]-expected[i]*(800*scale/width))<1e-4f,"Logo horizontal fit");
        // Vulkan flips Y compared to the original CPU particle projection.
        Check(std::abs(actual[i+1]+expected[i+1]*(600*scale/height))<1e-4f,"Logo vertical fit");
    }

    GpuTestReadback readback(host);
    readback.Allocate();
    std::string error;
    using Layer = VulkanLogoPresentation::RenderLayer;
    const auto draw = [&](std::optional<Layer> layer, std::array<std::uint8_t,4> clear={0,0,0,255}) {
        logo->PrepareFrame();
        Check(device.beginFrame(clear, error), error);
        if (layer) logo->Render(*layer);
        Check(device.endFrame(error), error);
        readback.Record();
        Check(device.present(error), error);
        host.WaitIdle();
        return readback.ReadRgb();
    };
    const auto black = draw(std::nullopt);
    Check(black != draw(std::nullopt, {255, 0, 0, 255}), "GPU readback did not change after an independent clear");
    logo->Advance(0.f);
    const auto first = draw(Layer::all);
    const auto firstStats = logo->LastFrameStats();
    const auto firstParticles = draw(Layer::particles);
    const auto firstClouds = draw(Layer::clouds);
    // The original scheduler advances task activation and particle emission
    // frame by frame. Exercise the same cadence as the player loop.
    std::size_t changed = 0;
    bool cloudPixels = firstClouds != black;
    for (int frame = 1; frame <= 120; ++frame) {
        logo->Advance(1.f / 60.f);
        if (frame % 15 != 0) continue;
        const auto later = draw(Layer::all);
        std::size_t frameChanges = 0;
        for (std::size_t i = 0; i < first.size(); i += 3)
            if (first[i] != later[i] || first[i + 1] != later[i + 1] || first[i + 2] != later[i + 2]) ++frameChanges;
        if (frameChanges > changed) changed = frameChanges;
        const auto stats = logo->LastFrameStats();
        const auto particles = draw(Layer::particles);
        const auto clouds = draw(Layer::clouds);
        cloudPixels |= clouds != black;
        std::cout << "Logo frame=" << frame << " particles=" << stats.visibleParticles
                  << " particleObjects=" << stats.particleObjects << " particleTriangles=" << stats.particleTriangles
                  << " animatedMaterials=" << stats.animatedMaterials << " transformedMaterials=" << stats.transformedMaterials
                  << " changedPixels=" << frameChanges
                  << " particleDataChanged=" << (stats.particleFingerprint != firstStats.particleFingerprint)
                  << " uvDataChanged=" << (stats.uvFingerprint != firstStats.uvFingerprint)
                  << " particlesDrawn=" << (particles != black) << " particlesChanged=" << (particles != firstParticles)
                  << " cloudsDrawn=" << (clouds != black) << " cloudsChanged=" << (clouds != firstClouds) << '\n';
    }
    std::size_t lit = 0;
    for (std::size_t i = 0; i < first.size(); i += 3) {
        if (first[i] || first[i + 1] || first[i + 2]) ++lit;
    }
    Check(lit > first.size() / 12, "original ZJM background must cover a substantial part of the frame");
    Check(changed > 0, "original ZJM animation did not change the captured frame");
    Check(cloudPixels, "original ZJM_trans cloud layer produced no GPU pixels in 120 frames");
    std::cout << "Logo readback lit=" << lit << " changed=" << changed << '\n';
    if (argc == 9) {
        auto menu = pal4::rmlui::CreateMainMenuView(platform.UiContext(), argv[4]);
        menu->SetSettingsAvailable(true);
        menu->PointerMove(400,300);
        logo->PrepareFrame();
        Check(device.beginFrame({0,0,0,255}, error), error);
        platform.UiFrames().Draw([&]{ logo->Render(); menu->Draw(0); });
        Check(device.endFrame(error), error);
        readback.Record();
        Check(device.present(error), error);
        host.WaitIdle();
        auto rgb=readback.ReadRgb();
        std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> surface(
            SDL_CreateRGBSurfaceWithFormatFrom(rgb.data(), width, height, 24, width*3, SDL_PIXELFORMAT_RGB24),
            SDL_FreeSurface);
        Check(surface && SDL_SaveBMP(surface.get(),argv[8])==0,SDL_GetError());
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
