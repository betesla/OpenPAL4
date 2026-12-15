#include "binding.h"
#include "vulkan_host.h"
#include "core/session/game_session.h"
#include "core/scene/game_scene_renderer.h"
#include "core/effects/render_backend.h"

#include <memory>
#include <stdexcept>

namespace pal4::vulkan {
void BindChapterRenderer(portable::ChapterHost& chapter, portable::RenderBackend& backend, Host& host,bool logicalCanvas,bool disableShadows) {
    if (chapter.scene_renderer || chapter.prepare_scene_target)
        throw std::logic_error("chapter renderer is already bound");
    auto renderer = std::make_unique<portable::ChapterSceneRenderer>(backend,disableShadows?portable::ChapterShadowMode::disabled:portable::ChapterShadowMode::original);
    chapter.prepare_scene_target = [&host,logicalCanvas](int width, int height) {
        // Chapter target selection precedes RenderDevice::beginFrame. The
        // backend, not this callback, acquires and starts the Vulkan frame.
        if (width <= 0 || height <= 0)
            throw std::logic_error("chapter target requires valid dimensions");
        if(logicalCanvas){if(width!=800||height!=600)throw std::logic_error("chapter logical target must be 800x600");return;}
        const auto extent = host.extent();
        if (static_cast<std::uint32_t>(width) != extent.width || static_cast<std::uint32_t>(height) != extent.height)
            throw std::logic_error("chapter target size does not match the active Vulkan swapchain");
    };
    chapter.scene_renderer = std::move(renderer);
}
}
