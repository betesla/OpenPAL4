#pragma once

#include "core/effects/portable_shadow_camera.h"

namespace pal4::vulkan {
// Device and its librw Engine must outlive the camera.
std::unique_ptr<portable::ShadowCamera> CreateVulkanShadowCamera(portable::RenderDevice&);
}
