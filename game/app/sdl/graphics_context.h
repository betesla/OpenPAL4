#pragma once
#include <cstdint>
#include <memory>
#include <optional>
struct SDL_Window;
namespace pal4::sdl_game {
// Owns the player's SDL window and graphics context; SDL itself outlives it.
class GraphicsContext {
public:
    virtual ~GraphicsContext()=default;
    virtual SDL_Window* Window() const noexcept=0;
};
std::unique_ptr<GraphicsContext> CreateVulkanGraphicsContext(const char* title,int width,int height,std::uint32_t flags,
                                                            std::optional<int> display={});
}
