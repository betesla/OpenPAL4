#pragma once
#include "render/librw/librw_render_backend.h"
#include <SDL.h>

namespace pal4::graphics {
// Host-owned context must remain current and outlive all returned resources.
// Scene/actor owners retain the library device even if the factory is released.
std::unique_ptr<portable::RenderBackend> CreateLibrwSdlBackend(
    SDL_Window*,SDL_GLContext,std::string& error,LibrwBackendOptions={});
// Test/headless composition only: explicitly requires SDL_VIDEODRIVER=offscreen.
std::unique_ptr<portable::RenderBackend> CreateOffscreenLibrwBackend(std::string& error,LibrwBackendOptions={});
}
