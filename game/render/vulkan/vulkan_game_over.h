#pragma once

#include <functional>
#include <memory>

namespace pal4::portable { class RenderBackend; struct ChapterHost; }
namespace pal4::sdl_game { class ChapterGameOverImage; class FramePlatform; }

namespace pal4::vulkan {
// Register once per chapter session. The state registry owns the image until
// state 7 leaves. Logo requests are deferred to the player loop.
class VulkanGameOver final {
public:
    VulkanGameOver(portable::ChapterHost&, portable::RenderBackend&,
                   std::function<void()> requestLogo);
    bool Active() const;
    void Draw(sdl_game::FramePlatform&);

private:
    portable::ChapterHost& chapter_;
    std::shared_ptr<sdl_game::ChapterGameOverImage> image_;
};
}
