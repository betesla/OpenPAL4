#pragma once

#include "vulkan_render_device.h"
#include <filesystem>

namespace pal4::vulkan {
// Installs a projection owner on the device. The host outlives the device.
void InstallShadowProjection(Host&,portable::RenderDevice&,
                             const std::filesystem::path& vertex,const std::filesystem::path& fragment);
}
