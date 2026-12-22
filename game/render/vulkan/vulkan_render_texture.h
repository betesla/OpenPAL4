#pragma once

#include "core/effects/render_texture.h"
#include "vulkan_host.h"

#include <memory>
#include <string>

namespace pal4::portable { class RenderDevice; }

namespace pal4::vulkan {
// Borrows the owning device and Host. Retire after deselection and before
// destroying either owner. The framebuffer attachment view uses identity
// components; sampling rgb8 through sampledView() exposes opaque alpha.
class VulkanRenderTexture final : public portable::RenderTexture {
public:
    // Shader-only FP16 targets never participate in the portable byte snapshot API.
    enum class Storage { bytes, linear16 };
    VulkanRenderTexture(Host&, portable::RenderDevice&, const portable::RenderTextureOptions&);
    VulkanRenderTexture(Host&, portable::RenderDevice&, const portable::RenderTextureOptions&, Storage);
    ~VulkanRenderTexture() override;

    const portable::RenderTextureOptions& options() const override;
    portable::RenderTexturePixels CapturePixels() const override;
    void RestorePixels(const portable::RenderTexturePixels&) override;

    portable::RenderDevice& owner() const noexcept;
    VkExtent2D extent() const noexcept;
    VkImage colorImage() const noexcept;
    VkImageView colorView() const noexcept;
    VkFormat colorFormat() const noexcept;
    VkImageView sampledView() const noexcept;
    VkImage depthImage() const noexcept;
    VkImageView depthView() const noexcept;
    VkFormat depthFormat() const noexcept;
    // Queued masks use the same single-sample clear pass and immutable views
    // for the target's lifetime. The returned framebuffer is borrowed.
    VkFramebuffer ShadowFramebuffer(VkRenderPass clearPass);
    // Call after successful GPU submission; the render pass must leave color
    // in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL.
    void MarkColorWritten() noexcept;
    bool hasColorContents() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::unique_ptr<portable::RenderTexture> CreateVulkanRenderTexture(
    Host&, portable::RenderDevice&, const portable::RenderTextureOptions&, std::string& error);
}
