#pragma once
#include <SDL.h>
#include <cstdint>
namespace pal4::sdl_game {
inline std::uint64_t Ticks(){const auto value=SDL_GetPerformanceCounter(),frequency=SDL_GetPerformanceFrequency();return value/frequency*1000+(value%frequency)*1000/frequency;}
}
