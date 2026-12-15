#pragma once
struct SDL_Window;
namespace pal4::vulkan {class SdlPlayerPlatform;}
namespace pal4::sdl_game {
struct LaunchOptions;
int RunMaterialReview(SDL_Window*,vulkan::SdlPlayerPlatform&,const LaunchOptions&);
}
