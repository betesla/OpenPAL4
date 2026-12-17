#pragma once
#include "core/effects/effect_renderer.h"
#include "vulkan_render_device.h"
#include <filesystem>
#include <memory>
namespace pal4::vulkan {
struct EffectRasterPool;
std::shared_ptr<EffectRasterPool> CreateEffectRasterPool();
std::unique_ptr<portable::EffectRenderer> CreateVulkanEffectRenderer(
    Host&,portable::RenderDevice&,const std::filesystem::path&,const std::filesystem::path&,
    std::shared_ptr<EffectRasterPool> pool = {});
}
