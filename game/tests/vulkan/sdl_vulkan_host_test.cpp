#include "../../render/vulkan/sdl_vulkan_host.h"

#include <iostream>
#include <stdexcept>
#include <string>

#include "vulkan_host_test_util.h"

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
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result=1; }
    SDL_DestroyWindow(window); SDL_Quit(); return result;
}
