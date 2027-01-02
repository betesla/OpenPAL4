#pragma once
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <limits>

namespace pal4::vulkan::capture_detail {
// GM20B's shared heap may expose compatible optimal images without the
// DEVICE_LOCAL hint. As for the VI attachment, prefer that hint but never
// require it. A normal transfer image cannot use protected or transient RAM.
struct SceneImageMemoryTypes {
    std::array<std::uint32_t,VK_MAX_MEMORY_TYPES> indices{};
    std::uint32_t count{};
    SceneImageMemoryTypes(const VkPhysicalDeviceMemoryProperties& p,std::uint32_t allowed) noexcept {
        for(bool preferLocal:{true,false}){
            for(std::uint32_t i=0;i<p.memoryTypeCount;++i){
                const auto flags=p.memoryTypes[i].propertyFlags;
                if(!(allowed&(1u<<i)) || (flags&(VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT|VK_MEMORY_PROPERTY_PROTECTED_BIT)) ||
                   bool(flags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)!=preferLocal)continue;
                indices[count++]=i;
            }
        }
    }
};

// Both optimal images use the host format and native extent. Do not put
// sRGB conversion or channel remapping into the clean-scene capture path.
inline constexpr bool SupportsSceneBlit(VkFormat format,VkFormatFeatureFlags features,VkExtent2D extent) noexcept {
    constexpr VkFormatFeatureFlags required=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT;
    constexpr auto limit=std::uint32_t(std::numeric_limits<std::int32_t>::max());
    return format==VK_FORMAT_R8G8B8A8_UNORM && (features&required)==required &&
           extent.width && extent.height && extent.width<=limit && extent.height<=limit;
}

// CaptureSize has validated area against the full native backing image.
// Keep source coordinates and row stride identical to the CPU capture path.
struct SceneImageRegion {
    VkExtent2D extent;
    VkRect2D area;

    VkImageCopy Retain() const noexcept {
        VkImageCopy copy{};
        copy.srcSubresource=copy.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.srcOffset=copy.dstOffset={area.offset.x,area.offset.y,0};
        copy.extent={area.extent.width,area.extent.height,1};
        return copy;
    }
    VkImageBlit RetainBlit() const noexcept {
        const auto copy=Retain();
        VkImageBlit blit{};
        blit.srcSubresource=blit.dstSubresource=copy.srcSubresource;
        // Identical half-open rectangles map every texel center to itself,
        // including an offset viewport. No resampling or viewport expansion.
        blit.srcOffsets[0]=blit.dstOffsets[0]=copy.srcOffset;
        blit.srcOffsets[1]=blit.dstOffsets[1]={
            area.offset.x+static_cast<std::int32_t>(area.extent.width),
            area.offset.y+static_cast<std::int32_t>(area.extent.height),1};
        return blit;
    }
    VkBufferImageCopy Readback() const noexcept {
        VkBufferImageCopy copy{};
        copy.bufferOffset=(VkDeviceSize(area.offset.y)*extent.width+VkDeviceSize(area.offset.x))*4;
        copy.bufferRowLength=extent.width;
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageOffset={area.offset.x,area.offset.y,0};
        copy.imageExtent={area.extent.width,area.extent.height,1};
        return copy;
    }
};
} // namespace pal4::vulkan::capture_detail
