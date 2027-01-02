#pragma once
#include "ui/game/dialog_assets.h"
#include "vulkan_render_device.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
namespace Rml { class RenderInterface; }
namespace pal4::vulkan {
// Requires a running librw Vulkan engine, an active RenderDevice frame during
// Rml rendering, and destruction before the engine/backend is shut down.
std::unique_ptr<Rml::RenderInterface> CreateRmlVulkanRenderer(
    Host&, portable::RenderDevice&, const std::filesystem::path&, const std::filesystem::path&, portable::UiReader);
void SetRmlVulkanLogicalSize(Rml::RenderInterface&,int width,int height);
// Replaces pixels of an existing renderer-owned texture while keeping its GPU
// image and descriptor set alive (used for streaming video frames).
void UpdateRmlVulkanTexture(Rml::RenderInterface&,std::uintptr_t texture,
                            std::span<const std::uint8_t> rgba,int width,int height);
}
