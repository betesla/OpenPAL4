#pragma once
#include <memory>
#include <filesystem>
namespace pal4::portable {class RenderBackend;class IChapterCombatGraphicsServices;}
namespace pal4::vulkan {
class Host;
// Borrows the Vulkan host and backend. Both must outlive the service and every
// screen catalog it creates. MatFX creation reports its unsupported status.
std::unique_ptr<portable::IChapterCombatGraphicsServices> CreateVulkanCombatGraphicsServices(
    Host&,portable::RenderBackend&,const std::filesystem::path& gameData={});
}
