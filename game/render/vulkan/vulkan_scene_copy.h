#pragma once
#include "vulkan_render_texture.h"
#include "vulkan_render_device.h"

namespace pal4::vulkan {
// Snapshot the current viewport without a host readback. The device resumes
// the main pass with the original color and depth attachments intact.
// The destination must outlive the completion callback / frame submission.
inline void CopySceneColor(Host& host_, portable::RenderDevice& device_, VulkanRenderTexture& destinationImage) {
    if(!IsFrameActive(device_))throw std::logic_error("Scene CG capture requires an active frame");
    auto* target=&destinationImage;
    VkFormatProperties source{},destination{};vkGetPhysicalDeviceFormatProperties(host_.physicalDevice(),host_.format(),&source);vkGetPhysicalDeviceFormatProperties(host_.physicalDevice(),target->colorFormat(),&destination);
    if(!(source.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT) || !(destination.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT))throw std::runtime_error("Scene CG requires Vulkan image blitting");
    auto* host=&host_;const auto viewport=ActiveViewport(device_);
    const bool initialized=target->hasColorContents();
    SplitFrameForSceneCapture(device_,[host,target,viewport,initialized]{
        const auto command=host->commandBuffer();VkImageMemoryBarrier barriers[2]{};
        for(auto& barrier:barriers){barrier.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};}
        barriers[0].image=host->currentImage();barriers[0].oldLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;barriers[0].newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barriers[0].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;barriers[0].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        barriers[1].image=target->colorImage();barriers[1].oldLayout=initialized?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED;barriers[1].newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barriers[1].srcAccessMask=initialized?VK_ACCESS_SHADER_READ_BIT:0;barriers[1].dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,barriers);
        VkImageBlit blit{};blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        blit.srcOffsets[0]={viewport.offset.x,viewport.offset.y,0};blit.srcOffsets[1]={viewport.offset.x+static_cast<int32_t>(viewport.extent.width),viewport.offset.y+static_cast<int32_t>(viewport.extent.height),1};
        const auto extent=target->extent();blit.dstOffsets[1]={static_cast<int32_t>(extent.width),static_cast<int32_t>(extent.height),1};
        vkCmdBlitImage(command,host->currentImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,target->colorImage(),VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_NEAREST);
        barriers[0].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barriers[0].newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;barriers[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;barriers[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barriers[1].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barriers[1].newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;barriers[1].srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barriers[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,2,barriers);
    },[target]{target->MarkColorWritten();});
}
}
