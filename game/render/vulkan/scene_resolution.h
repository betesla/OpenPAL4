#pragma once
#include "vulkan_host.h"
#include "../../../launcher/core/render_scale.h"

namespace pal4::vulkan {
// The camera and pointer continue to use display pixels. Only the main
// scene render area, its MSAA attachment and raster viewport are reduced.
constexpr VkExtent2D SceneExtent(VkExtent2D display, unsigned percent) noexcept {
    percent=NormalizeRenderScalePercent(percent);
    const auto scaled=[percent](std::uint32_t side) {
        return static_cast<std::uint32_t>((std::uint64_t(side)*percent+50)/100);
    };
    if(display.width<8 || display.height<6)return display;
    return {scaled(display.width),scaled(display.height)};
}

inline bool CanUpscale(const Host& host) {
    if(!host.canWriteMainImage())return false;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(host.physicalDevice(),host.format(),&properties);
    constexpr auto required=VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    return (properties.optimalTilingFeatures & required)==required;
}

// Keep the swapchain image as the scene resolve target, including mid-scene
// copies and postprocessing. A blit may not overlap its source: stage just
// the *rendered* rectangle before expanding it into the presentation image.
inline void UpscaleScene(Host& host,VkImage scratch,VkExtent2D scene) {
    const auto command=host.commandBuffer();
    const auto output=host.currentImage();
    const auto display=host.extent();
    constexpr auto src=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto dst=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto read=VK_ACCESS_TRANSFER_READ_BIT,write=VK_ACCESS_TRANSFER_WRITE_BIT;
    constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto color=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const auto barrier=[](VkImage image,VkImageLayout from,VkImageLayout to,
                          VkAccessFlags before,VkAccessFlags after) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask=before;b.dstAccessMask=after;
        b.oldLayout=from;b.newLayout=to;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        return b;
    };
    VkImageMemoryBarrier barriers[]={
        barrier(output,kMainImageLayout,src,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,read),
        barrier(scratch,VK_IMAGE_LAYOUT_UNDEFINED,dst,0,write)
    };
    // Scratch is shared by queued frames; include the previous blit's read.
    vkCmdPipelineBarrier(command,color|transfer,transfer,0,0,nullptr,0,nullptr,2,barriers);
    VkImageCopy copy{};
    copy.srcSubresource=copy.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    copy.extent={scene.width,scene.height,1};
    vkCmdCopyImage(command,output,src,scratch,dst,1,&copy);
    barriers[0]=barrier(output,src,dst,read,write);
    barriers[1]=barrier(scratch,dst,src,write,read);
    vkCmdPipelineBarrier(command,transfer,transfer,0,0,nullptr,0,nullptr,2,barriers);
    VkImageBlit blit{};
    blit.srcSubresource=blit.dstSubresource=copy.srcSubresource;
    blit.srcOffsets[1]={int(scene.width),int(scene.height),1};
    blit.dstOffsets[1]={int(display.width),int(display.height),1};
    vkCmdBlitImage(command,scratch,src,output,dst,1,&blit,VK_FILTER_LINEAR);
    barriers[0]=barrier(output,dst,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,write,
                        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    vkCmdPipelineBarrier(command,transfer,color,0,0,nullptr,0,nullptr,1,barriers);
}
} // namespace pal4::vulkan
