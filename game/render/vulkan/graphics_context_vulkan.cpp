#include "../../app/sdl/graphics_context.h"
#include <SDL.h>
#include <stdexcept>
namespace pal4::sdl_game {
namespace {
class VulkanGraphicsContext final : public GraphicsContext {
    SDL_Window* window_{};
public:
    VulkanGraphicsContext(const char* title,int width,int height,std::uint32_t flags,std::optional<int> display){
#ifdef __SWITCH__
        // Switch input uses SDL events and controllers without opening SDL video.
        (void)title; (void)width; (void)height; (void)flags; (void)display;
#else
        const int position=display?SDL_WINDOWPOS_CENTERED_DISPLAY(*display):SDL_WINDOWPOS_CENTERED;
#ifdef PAL4_R36S
        // SDL's dummy window provides coordinates and input, not a WSI surface.
        window_=SDL_CreateWindow(title,position,position,width,height,flags);
#else
        window_=SDL_CreateWindow(title,position,position,width,height,SDL_WINDOW_VULKAN|flags);
#endif
        if(!window_)throw std::runtime_error(SDL_GetError());
        if (display && SDL_GetWindowDisplayIndex(window_)!=*display) {
            SDL_DestroyWindow(window_);
            window_=nullptr;
            throw std::runtime_error("SDL Vulkan window did not open on the selected test display");
        }
#endif
    }
    ~VulkanGraphicsContext()override{if(window_)SDL_DestroyWindow(window_);}
    SDL_Window* Window()const noexcept override{return window_;}
};
}
std::unique_ptr<GraphicsContext> CreateVulkanGraphicsContext(const char* title,int width,int height,std::uint32_t flags,
                                                            std::optional<int> display){
    return std::make_unique<VulkanGraphicsContext>(title,width,height,flags,display);
}
}
