#pragma once
#include <SDL.h>
#ifdef __SWITCH__
#include "../../ports/switch/tap.h"
#endif

namespace pal4::sdl_game {
// VI owns the Switch surface. Its native touch coordinates remain 1280x720
// even when there is no SDL video subsystem or window.
inline void PointerSize(SDL_Window *window, int *width, int *height) {
#ifdef __SWITCH__
    (void)window;
    *width = switch_game::touchWidth;
    *height = switch_game::touchHeight;
#else
    SDL_GetWindowSize(window, width, height);
#endif
}
} // namespace pal4::sdl_game
