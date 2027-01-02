#pragma once

#include "../../core/base/performance_policy.h"
#include <array>
#include <cstddef>
#include <utility>
#include <vulkan/vulkan.h>

namespace pal4::vulkan {
// UI rasters can also be cacheable. Their tiling choice is independent of
// scene images and of whether completed staging blocks can be reused.
constexpr bool UseOptimalTextureUpload(const performance::Policy& policy,bool ui,bool cacheable,
                                       bool supportsOptimal,bool supportsLinear) noexcept {
    const bool prefer=ui?policy.preferOptimalUi:(policy.preferOptimalCached && cacheable);
    return supportsOptimal && (prefer || !supportsLinear);
}

// The command and staging buffer never outlive their pool and allocation.
// Pixel images, samplers and descriptor sets are NOT recycled here.
struct TextureUpload {
    VkFence fence{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    VkDeviceSize capacity{},allocated{};
    bool coherent{};

    void Release(VkDevice device) noexcept {
        if(fence)vkDestroyFence(device,fence,nullptr);
        if(pool)vkDestroyCommandPool(device,pool,nullptr);
        if(buffer)vkDestroyBuffer(device,buffer,nullptr);
        if(memory)vkFreeMemory(device,memory,nullptr);
        *this={};
    }
};

class TextureUploadPool {
    // Per raster, including each distinct effect pipeline's raster. The
    // byte budget counts real allocations, not the smaller pixel payloads.
    static constexpr const auto& limits=performance::policy;
    static_assert(!limits.reuseUploads || limits.uploadSlots>0);
    static constexpr auto smallSlots=limits.uploadSlots-limits.uploadSlots/4;
    std::array<TextureUpload,limits.reuseUploads?limits.uploadSlots:1> ready_{};
    std::size_t count_{};
    VkDeviceSize bytes_{};
public:
    // Called only after a successful fence wait. Never block to fill the pool.
    bool KeepCompleted(TextureUpload& upload) noexcept {
        if(!limits.reuseUploads || !upload.capacity || upload.allocated<upload.capacity ||
           count_==ready_.size() || upload.allocated>limits.uploadBudgetBytes-bytes_)return false;
        // Initial HUD icons must not occupy every slot before a moving map
        // arrives. Large transfers should not monopolize the byte budget.
        if(upload.capacity>limits.uploadMaxBytes || (count_>=smallSlots && upload.capacity<=64*1024))return false;
        bytes_+=upload.allocated;
        ready_[count_++]=std::exchange(upload,{});
        return true;
    }
    TextureUpload Take(VkDeviceSize bytes) noexcept {
        auto best=count_;
        for(std::size_t i=0;i<count_;++i)
            if(ready_[i].capacity>=bytes && (best==count_ || ready_[i].capacity<ready_[best].capacity))
                best=i;
        if(best==count_)return {};
        auto upload=ready_[best];
        bytes_-=upload.allocated;
        ready_[best]=ready_[--count_];
        ready_[count_]={};
        return upload;
    }
    void Clear(VkDevice device) noexcept {
        while(count_)ready_[--count_].Release(device);
        bytes_=0;
    }
};
} // namespace pal4::vulkan
