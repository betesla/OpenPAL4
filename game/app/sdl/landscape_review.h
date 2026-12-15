#pragma once
#include <filesystem>
struct SDL_Window;
namespace pal4::vulkan { class SdlPlayerPlatform; }
namespace pal4::sdl_game {
// Returns zero after normal completion; throws on invalid data/render failure.
int RunLandscapeReview(SDL_Window*, pal4::vulkan::SdlPlayerPlatform&,
                       const std::filesystem::path& package,
                       const std::filesystem::path& logs, int frameLimit);
}
