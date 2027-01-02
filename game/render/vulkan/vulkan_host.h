#pragma once

#include <vulkan/vulkan.h>
#include "render/directional_light.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <string_view>

namespace pal4::vulkan {
struct RayQueryDevice;
class RayFrame;
struct DirectionalFrame;

// Direct scanout hosts transfer the completed attachment instead of presenting
// a WSI image. Mid-frame copies must restore the same layout the pass expects.
#if defined(__SWITCH__) || defined(PAL4_R36S)
inline constexpr auto kMainImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
#else
inline constexpr auto kMainImageLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
#endif

// GPU resources borrowing these handles must retire before the host.
class Host {
public:
    using ResourceLimitsWriter = std::function<void(std::ostream&)>;
    struct GpuTiming {
        double sceneMs{}, blitMs{};
        bool supported{}, sceneValid{}, blitValid{};
    };

    virtual ~Host() = default;
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    // A minimized or out-of-date surface may decline the frame. The current
    // command buffer belongs to the host; the renderer records into it.
    virtual bool BeginFrame() = 0;
    virtual void SubmitAndPresent() = 0;
    virtual void DiscardFrame() = 0;
    // Offscreen work does not acquire or present any swapchain image.
    virtual void BeginOffscreen() = 0;
    virtual void SubmitOffscreen() = 0;
    virtual void Resize() = 0;
    virtual void SetSurfaceAvailable(bool) {}
    virtual bool HasSurface() const noexcept { return true; }
    virtual void SetUncappedPresentation(bool enabled) = 0;
    virtual VkPresentModeKHR presentationMode() const noexcept = 0;
    // Effective sampler limit enabled on this logical device, fixed at creation.
    virtual float sceneAnisotropy() const noexcept { return 1.f; }
    virtual void WaitIdle() = 0;
    virtual void WaitFrameSubmission() = 0;

    // Slot count is stable for the host lifetime. After a successful begin,
    // frameSlot identifies the frame resources safe for the renderer to reuse.
    virtual std::uint32_t frameSlotCount() const noexcept { return 1; }
    virtual std::uint32_t frameSlot() const noexcept { return 0; }
    // When true, auxiliary passes also rotate through the submission slots
    // and may retain their framebuffer until that slot is acquired again.
    virtual bool queuedShadowPasses() const noexcept { return false; }
    // A host may defer masks, compute and texture transfers until scene submit.
    // On acceptance it owns the fence reset and submission, not the objects.
    // Before reusing either object the caller must drain its pending batch.
    virtual void BeginShadowMask() { BeginOffscreen(); }
    virtual bool DeferSceneDependency(VkCommandBuffer,VkFence) { return false; }
    virtual void FlushDependencyForReuse(VkFence) {}
    virtual GpuTiming LastGpuTiming() const noexcept { return {}; }
    // Optional diagnostics. The writer borrows this host and samples live
    // platform resource usage on each call.
    virtual ResourceLimitsWriter CreateResourceLimitsWriter() const { return {}; }

    // The renderer retires framebuffers before the swapchain attachments.
    virtual void BindSwapchainRetirement(std::function<void()> callback) = 0;
    virtual void UnbindSwapchainRetirement() noexcept = 0;
    // [PAL4_OHOS 启用] 持久化 VkPipelineCache；非鸿蒙平台保持 VK_NULL_HANDLE，
    // 行为与上游完全一致。GPU 管线编译结果可跨启动复用，避免每次冷启动重编。
    virtual VkPipelineCache pipelineCache() const noexcept { return VK_NULL_HANDLE; }
    // [PAL4_OHOS 启用] 预热完成后立即把管线缓存落盘，减少异常退出造成的重复编译。
    virtual void FlushPipelineCache() {}
    virtual VkDevice device() const noexcept = 0;
    virtual VkPhysicalDevice physicalDevice() const noexcept = 0;
    virtual VkQueue queue() const = 0;
    virtual std::uint32_t queueFamily() const noexcept = 0;
    virtual VkCommandBuffer commandBuffer() const noexcept = 0;
    virtual VkImage currentImage() const noexcept = 0;
    virtual VkImageView currentImageView() const noexcept = 0;
    virtual VkFormat format() const noexcept = 0;
    virtual VkExtent2D extent() const noexcept = 0;
    // Transfer destination usage is optional on a WSI surface.
    virtual bool canWriteMainImage() const noexcept { return false; }

    virtual std::filesystem::path ResolveShaderPath(
        const std::filesystem::path& primaryShader, std::string_view filename) const {
        return primaryShader.parent_path() / filename;
    }

    // Device creation only: no effect is active just because this is non-null.
    // Include ray_query_device.h in passes that need the borrowed dispatch table.
    virtual const RayQueryDevice* rayQueryDevice() const noexcept { return nullptr; }
    virtual RayFrame* rayFrame() noexcept { return nullptr; }
    virtual bool SetDirectionalLight(const portable::DirectionalLight&) noexcept {return false;}
    virtual DirectionalFrame* directionalFrame() noexcept {return nullptr;}
    virtual bool directionalCounters()const noexcept{return false;}
    virtual bool wantsBounce()const noexcept{return false;}
protected:
    Host() = default;
};

}  // namespace pal4::vulkan
