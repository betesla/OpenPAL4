#include "sdl_vulkan_surface.h"

namespace pal4::vulkan {
std::unique_ptr<Host> CreateSdlHost(SDL_Window* window) {
    return CreateSdlSurfaceHost(window, HostPolicy{VK_API_VERSION_1_2, true, false});
}
void HandleSdlWindowEvent(Host& host, SDL_Window* window, const SDL_Event& event) {
    HandleSdlSurfaceResize(host, window, event);
}
bool SdlHostSurfaceReady(const Host& host) noexcept {
    const auto* surface = dynamic_cast<const SurfaceHost*>(&host);
    return surface && surface->ReadyToPresent();
}
}
