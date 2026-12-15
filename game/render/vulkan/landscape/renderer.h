#pragma once
#include "package.h"
#include "lighting.h"
#include "core/scene/scene_world_renderer.h"

namespace pal4::portable { class RenderDevice; }
namespace pal4::vulkan { class Host; }

namespace pal4::vulkan::landscape {
// An alternate static world source, not a presentation layer. The normal
// SceneWorldRenderer still owns actor membership and draw order.
std::unique_ptr<portable::SceneWorldRenderer> CreateWorld(
    Host&, portable::RenderDevice&, const std::filesystem::path&);
std::span<const View> Views(const portable::SceneWorldRenderer&);
// Call after setting the game camera and before beginning the main pass.
struct FrameOptions {
    bool clearGrade = true;
    float fixedSeconds = -1.f; // non-negative only for matched still comparisons
    Lighting lighting{};
};
void Prepare(portable::SceneWorldRenderer&, FrameOptions = {});

class Renderer final {
public:
    Renderer(Host&,portable::RenderDevice&,const std::filesystem::path&);
    ~Renderer();
    void Prepare(FrameOptions);
    void Render();
    std::span<const View> views() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
