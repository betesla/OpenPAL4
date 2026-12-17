#include "../../render/vulkan/sdl_vulkan_host.h"
#if defined(_WIN32)
#include "../../render/vulkan/sdl_vulkan_surface.h"
#include <SDL_vulkan.h>
#endif

#include <iostream>
#include <stdexcept>
#include <string>

#include "vulkan_host_test_util.h"

#if defined(_WIN32)
static_assert(!pal4::vulkan::NeedsSurfaceResize(VK_SUBOPTIMAL_KHR,true));
static_assert(pal4::vulkan::NeedsSurfaceResize(VK_SUBOPTIMAL_KHR,false));
static_assert(pal4::vulkan::NeedsSurfaceResize(VK_ERROR_OUT_OF_DATE_KHR,true));
static_assert(!pal4::vulkan::NeedsSurfaceResize(VK_ERROR_DEVICE_LOST,true));
#endif

int main() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::cerr << SDL_GetError() << '\n'; return 1; }
    SDL_Window* window=SDL_CreateWindow("PAL4 SDL Vulkan hidden test", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        800, 600, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    if (!window) { std::cerr << SDL_GetError() << '\n'; SDL_Quit(); return 1; }
    int result=0;
    try {
        auto host=pal4::vulkan::CreateSdlHost(window);
        ClearFrame(*host);
        SDL_SetWindowSize(window,640,480);
        SDL_PumpEvents();
        SDL_Event event{};
        while (SDL_PollEvent(&event)) pal4::vulkan::HandleSdlWindowEvent(*host,window,event);
        host->Resize();
        ClearFrame(*host);
        std::cout << "SDL Vulkan hidden window: clear/present and resize/present succeeded; extent="
                  << host->extent().width << 'x' << host->extent().height << '\n';
#if defined(_WIN32)
        host.reset();
        // Model a stale Android foreground event, then a fresh native window.
        unsigned attempts{};
        host=pal4::vulkan::CreateSdlSurfaceHost(window, {.apiVersion=VK_API_VERSION_1_1,.recoverSurfaceLoss=true},
            [&](VkInstance instance) -> VkSurfaceKHR {
                if (++attempts==2) return VK_NULL_HANDLE;
                VkSurfaceKHR surface{};
                if (!SDL_Vulkan_CreateSurface(window,instance,&surface))
                    throw std::runtime_error(SDL_GetError());
                return surface;
            });
        ClearFrame(*host);
        host->SetSurfaceAvailable(false);
        host->SetSurfaceAvailable(true);
        if (host->HasSurface() || pal4::vulkan::SdlHostSurfaceReady(*host) || host->BeginFrame())
            throw std::runtime_error("stale resume acquired a frame");
        host->SetSurfaceAvailable(true);
        host->SetSurfaceAvailable(true);
        if (!host->HasSurface() || !pal4::vulkan::SdlHostSurfaceReady(*host) || attempts!=3)
            throw std::runtime_error("surface restore was not idempotent");
        ClearFrame(*host);
        std::cout << "Stale resume, restore and present passed\n";
#endif
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result=1; }
    SDL_DestroyWindow(window); SDL_Quit(); return result;
}
