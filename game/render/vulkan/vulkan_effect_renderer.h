#pragma once
#include "core/effects/effect_renderer.h"
#include "vulkan_render_device.h"
#include <filesystem>
#include <memory>
namespace pal4::vulkan {
std::unique_ptr<portable::EffectRenderer> CreateVulkanEffectRenderer(
    Host&,portable::RenderDevice&,const std::filesystem::path&,const std::filesystem::path&);
}
