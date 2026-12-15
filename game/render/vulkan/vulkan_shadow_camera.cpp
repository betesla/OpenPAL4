#include "vulkan_shadow_camera.h"
#include "vulkan_render_device.h"
#include "../librw/shadow_camera_services.h"
#include <rw.h>

namespace pal4::vulkan {
std::unique_ptr<portable::ShadowCamera> CreateVulkanShadowCamera(portable::RenderDevice& device) {
    if (!device.resourceChangesAllowed())
        throw std::logic_error("Vulkan shadow camera creation requires an idle device");
    auto* creatingEngine = rw::engine;
    return graphics::CreateLibrwShadowCameraWithServices({
        device, {},
        [creatingEngine] {
            return rw::engine && rw::engine == creatingEngine && rw::Engine::state == rw::Engine::Started &&
                   rw::platform == rw::PLATFORM_VULKAN;
        },
        [&device] { return IsFrameActive(device); },
        [&device](rw::Camera&, portable::RenderTexture& to, portable::RenderTexture& from, bool repeated,
                  std::uint32_t iterations, std::string& error) {
            return repeated ? device.filterTexture(to, from, iterations, error)
                            : device.downsampleTexture(to, from, error);
        }
    });
}
}
