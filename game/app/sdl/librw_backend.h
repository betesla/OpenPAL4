#pragma once
#include "core/effects/render_backend.h"
#include <SDL.h>

namespace pal4::portable { struct ChapterHost; }
namespace pal4::sdl_game {
// Platform composition only. The caller owns the current SDL window/context
// until all backend leases retire. No window, context or swap is created here.
std::unique_ptr<portable::RenderBackend> CreateSdlLibrwBackend(
    SDL_Window*,SDL_GLContext,std::string& error);
// Backend must outlive the ChapterHost and its target callback.
void BindLibrwChapterHost(portable::ChapterHost&,portable::RenderBackend&);
}
