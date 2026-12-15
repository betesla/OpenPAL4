#pragma once
#include "core/session/cg.h"
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::portable {class RenderBackend;}
namespace pal4::vulkan {
class Host;
// Host/backend outlive the returned owner. Play/Reset/Suspend run while idle;
// Render runs after the scene and before HUD in the active main frame.
std::unique_ptr<portable::IChapterCg> CreateVulkanChapterCg(Host&,portable::RenderBackend&,
    std::function<std::filesystem::path()> gameData,
    std::filesystem::path vertexSpv,std::filesystem::path oldTvFragmentSpv);
}
