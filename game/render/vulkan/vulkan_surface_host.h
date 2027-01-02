#pragma once

#include "vulkan_host.h"

#include <algorithm>
#include <filesystem>
#include <limits>
#include <memory>
#include <span>

namespace pal4::vulkan {

// Arm SDEN-3735689, 3779191: a readonly SSBO load can execute even in
// inactive control flow (including the ordinary draw's unused skin path).
constexpr bool NeedsRobustBufferAccess(std::uint32_t vendor,std::string_view name) noexcept {
    return vendor==0x13b5 || name.starts_with("Mali-") || name.starts_with("Immortalis-");
}

struct HostPolicy {
    std::uint32_t apiVersion;
    bool recoverSurfaceLoss{};
    bool compositorHandlesOrientation{};
    bool followDrawableSize{};
    bool pipelineSceneSubmissions{};
    std::uint32_t sceneAnisotropy{1};
    std::uint32_t frameRateLimit{}; // 0: no software cap
    // [PAL4_OHOS 启用] 100 为默认原生分辨率；鸿蒙端由 PAL4_RENDER_SCALE 设为 50，
    // 由合成器 SCALE_TO_WINDOW_V2 拉伸，其他平台保持默认 100 不变。
    std::uint32_t renderScalePercent{100}; // 100: native drawable resolution
    // [PAL4_OHOS 路线] 可选 VkPipelineCache 持久化路径；空则仅使用内存缓存。
    // 由鸿蒙端 CreateSdlHost 通过 PAL4_PIPELINE_CACHE 环境变量注入沙箱路径。
    std::filesystem::path pipelineCachePath;
};

// Android's compositor may keep presenting an old buffer scaled to a newly
// laid-out SurfaceView. Request the measured size within the WSI limits.
// Preserve fixed desktop extents and never turn a suspended surface into 1x1.
// scalePercent < 100 requests a lower-resolution swapchain that the mobile
// compositor scales to the window (with OH_SCALING_MODE_SCALE_TO_WINDOW_V2).
constexpr VkExtent2D SwapchainSize(const VkSurfaceCapabilitiesKHR& caps,VkExtent2D drawable,
                                   bool followDrawableSize,
                                   std::uint32_t scalePercent=100) noexcept {
    const auto current=caps.currentExtent;
    if(!current.width || !current.height)return {};
    auto clampToCaps=[&](VkExtent2D value) noexcept {
        return VkExtent2D{std::clamp(value.width,caps.minImageExtent.width,caps.maxImageExtent.width),
                          std::clamp(value.height,caps.minImageExtent.height,caps.maxImageExtent.height)};
    };
    if(scalePercent!=100 && scalePercent>0){
        const auto source=!followDrawableSize &&
            current.width!=std::numeric_limits<std::uint32_t>::max() ? current : drawable;
        if(!source.width || !source.height || caps.minImageExtent.width>caps.maxImageExtent.width ||
           caps.minImageExtent.height>caps.maxImageExtent.height)return {};
        return clampToCaps({std::max(1u,source.width*scalePercent/100u),
                            std::max(1u,source.height*scalePercent/100u)});
    }
    if(!followDrawableSize && current.width!=std::numeric_limits<std::uint32_t>::max())return current;
    if(!drawable.width || !drawable.height || caps.minImageExtent.width>caps.maxImageExtent.width ||
       caps.minImageExtent.height>caps.maxImageExtent.height)return {};
    return {std::clamp(drawable.width,caps.minImageExtent.width,caps.maxImageExtent.width),
            std::clamp(drawable.height,caps.minImageExtent.height,caps.maxImageExtent.height)};
}
constexpr bool DrawableChanged(VkExtent2D previous,VkExtent2D next) noexcept {
    return previous.width!=next.width || previous.height!=next.height;
}

// A compositor rotating an identity swapchain may report SUBOPTIMAL on
// every frame. Recreating an identical swapchain cannot change that.
constexpr bool NeedsSurfaceResize(VkResult status, bool compositorRotating) noexcept {
    return status == VK_ERROR_OUT_OF_DATE_KHR ||
           (status == VK_SUBOPTIMAL_KHR && !compositorRotating);
}

// The supplied window and its callbacks must outlive the host. This shared
// Desktop uses one slot. Pipelined hosts rotate command slots for both
// auxiliary camera passes and scene frames, with at most two scenes in flight.
class SurfaceHost final : public Host {
public:
    using CreateSurface = std::function<VkSurfaceKHR(VkInstance)>;
    using DrawableExtent = std::function<VkExtent2D()>;
    SurfaceHost(std::span<const char* const> instanceExtensions,
                CreateSurface createSurface, DrawableExtent drawableExtent,
                HostPolicy policy);
    ~SurfaceHost() override;

    bool BeginFrame() override;
    void SubmitAndPresent() override;
    void DiscardFrame() override;
    void BeginOffscreen() override;
    void SubmitOffscreen() override;
    void Resize() override;
    void SetSurfaceAvailable(bool available) override;
    bool HasSurface() const noexcept override;
    bool ReadyToPresent() const noexcept;
    void SetUncappedPresentation(bool enabled) override;
    VkPresentModeKHR presentationMode() const noexcept override;
    float sceneAnisotropy() const noexcept override;
    void WaitIdle() override;
    void WaitFrameSubmission() override;
    GpuTiming LastGpuTiming() const noexcept override;
    const RayQueryDevice* rayQueryDevice() const noexcept override;
    RayFrame* rayFrame() noexcept override;
    bool SetDirectionalLight(const portable::DirectionalLight&) noexcept override;
    DirectionalFrame* directionalFrame() noexcept override;
    bool directionalCounters()const noexcept override;
    bool wantsBounce()const noexcept override;
    ResourceLimitsWriter CreateResourceLimitsWriter() const override;
    std::uint32_t frameSlotCount() const noexcept override;
    std::uint32_t frameSlot() const noexcept override;
    bool queuedShadowPasses() const noexcept override { return frameSlotCount()>1; }
    void BindSwapchainRetirement(std::function<void()> callback) override;
    void UnbindSwapchainRetirement() noexcept override;
    VkPipelineCache pipelineCache() const noexcept override;
    void FlushPipelineCache() override;
    VkDevice device() const noexcept override;
    VkPhysicalDevice physicalDevice() const noexcept override;
    VkQueue queue() const noexcept override;
    std::uint32_t queueFamily() const noexcept override;
    VkCommandBuffer commandBuffer() const noexcept override;
    VkImage currentImage() const noexcept override;
    VkImageView currentImageView() const noexcept override;
    VkFormat format() const noexcept override;
    VkExtent2D extent() const noexcept override;
    bool canWriteMainImage() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace pal4::vulkan
