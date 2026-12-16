#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

std::array<Vertex, 3> Triangle(float x, float y, float z) {
    return {{{{x-.32f,y-.20f,z},{.5f,.5f},{0,0},{1,1,1,1}},
             {{x+.32f,y-.20f,z},{.5f,.5f},{0,0},{1,1,1,1}},
             {{x,y+.35f,z},{.5f,.5f},{0,0},{1,1,1,1}}}};
}
}

int main(int argc, char** argv) try {
    Check(argc == 3, "usage: pal4-vulkan-effect-draw-test VERT_SPV FRAG_SPV");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct SdlScope { ~SdlScope() { SDL_Quit(); } } sdl;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 effect Vulkan readback", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                         320, 240, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    Check(bool(window), SDL_GetError());
    auto host = CreateSdlHost(window.get());
    auto backend = CreateVulkanBackend(*host, argv[1], argv[2]);
    auto& device = backend->device();
    auto effect = backend->createEffect();
    Texture red{1,1,{255,0,0,128},true,TextureFilter::nearest,TextureAddress::clamp};
    RenderCamera camera;
    camera.projection = RenderProjection::parallel;
    camera.viewWindow = {1,1};
    camera.nearPlane = 1.f;
    camera.farPlane = 10.f;
    std::string error;
    Check(device.setCamera(camera, error), error);

    const Draw textured{0,3,0,-1,{1,1,1,1}};
    const Draw opaque{0,3,-1,-1,{0,1,0,1}};
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    EffectRenderState depthWrite;
    depthWrite.depth_write = true;
    depthWrite.blend = false;
    EffectRenderState alpha;
    GpuTestReadback readback(*host);
    readback.Allocate();
    const auto render = [&](bool moved) {
        if (!device.beginFrame({0,0,255,255}, error)) throw std::runtime_error(error);
        if (!moved) {
            effect->Build(std::span<const Texture>(&red, 1));
            bool rejected = false;
            try { effect->Build(std::span<const Texture>(&red, 1)); }
            catch (const std::logic_error&) { rejected = true; }
            Check(rejected, "effect rebuild during an active frame was not rejected");
        }
        const auto draw = [&](const auto& vertices, const Draw& command, const EffectRenderState& state) {
            Check(effect->Render(vertices, std::span<const Draw>(&command,1), identity, state) == 1,
                  "one Vulkan effect triangle was not submitted");
        };
        draw(Triangle(.5f,0,2), opaque, depthWrite);
        draw(Triangle(-.5f,moved?.6f:0.f,4), textured, alpha);
        auto overlay = alpha;
        overlay.depth_test = !moved;
        draw(Triangle(.5f,0,4), textured, overlay);
        // The default camera mirrors X, so Triangle is clockwise on screen.
        // A non-black backdrop distinguishes additive from ordinary alpha.
        auto glow = alpha;
        glow.destination = EffectBlendFactor::one;
        glow.cull = moved ? EffectCullMode::clockwise : EffectCullMode::counter_clockwise;
        auto face = Triangle(0,-.6f,4);
        if (moved) std::swap(face[0], face[1]);
        draw(face, textured, glow);
        std::swap(face[0], face[1]);
        draw(face, opaque, glow);
        if (!device.endFrame(error)) throw std::runtime_error(error);
        readback.Record();
        if (!device.present(error)) throw std::runtime_error(error);
        host->WaitIdle();
        return readback.ReadRgb();
    };
    const auto first = render(false);
    const auto second = render(true);
    const auto extent = host->extent();
    const auto rgb = [&](const auto& pixels, unsigned x, unsigned y) {
        const auto* p = pixels.data() + (std::size_t(y) * extent.width + x) * 3;
        return std::array<int,3>{p[0],p[1],p[2]};
    };
    const auto negativeX = extent.width * 3 / 4, positiveX = extent.width / 4;
    const auto yCenter = extent.height / 2, yMoved = extent.height / 5;
    const bool srgb = host->format() == VK_FORMAT_B8G8R8A8_SRGB || host->format() == VK_FORMAT_R8G8B8A8_SRGB;
    const int half = srgb ? 188 : 128;
    const auto mix = [&](std::array<int,3> pixel, unsigned backdrop) {
        return std::abs(pixel[0]-half)<7 && std::abs(pixel[backdrop]-half)<7 && pixel[3-backdrop]<5;
    };
    Check(mix(rgb(first,negativeX,yCenter),2), "textured half-alpha effect did not blend over blue");
    Check(rgb(first,positiveX,yCenter) == std::array<int,3>{0,255,0}, "occluded effect did not respect written depth");
    Check(rgb(second,negativeX,yCenter) == std::array<int,3>{0,0,255} &&
          mix(rgb(second,negativeX,yMoved),2), "updated effect vertices did not move the triangle");
    Check(mix(rgb(second,positiveX,yCenter),1), "effect with depth test disabled did not blend over green");
    for (const auto* frame : {&first, &second}) {
        const auto glow = rgb(*frame, extent.width/2, extent.height*4/5);
        Check(std::abs(glow[0]-half)<7 && glow[1]<5 && glow[2]>250,
              "wrong effect winding or additive glow over blue");
    }
    std::cout << "Vulkan effect readback passed for dynamic geometry, texture, blend, and depth\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
