#pragma once

#include "touch_controls.h"
#include <span>
#include <cstdint>

namespace pal4::sdl_game {
void ShareIosScreenshot(SDL_Window*, int width, int height, std::span<const std::uint8_t> rgba);
void AttachIosWindow(SDL_Window* window);
TouchInsets IosTouchInsets(SDL_Window* window);
}
