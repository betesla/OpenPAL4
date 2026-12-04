#pragma once
#include "../../render/vulkan/vulkan_host.h"
#include <stdexcept>
#include <string>

namespace {
void Check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(operation) + ": " + std::to_string(result));
}
void ClearFrame(pal4::vulkan::Host& host) {
    if (!host.BeginFrame()) throw std::runtime_error("hidden window has no drawable swapchain");
    VkAttachmentDescription attachment{};
    attachment.format=host.format(); attachment.samples=VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE; attachment.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; attachment.finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{}; subpass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount=1; subpass.pColorAttachments=&color;
    VkSubpassDependency dependency{}; dependency.srcSubpass=VK_SUBPASS_EXTERNAL; dependency.dstSubpass=0;
    dependency.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo renderInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    renderInfo.attachmentCount=1; renderInfo.pAttachments=&attachment; renderInfo.subpassCount=1;
    renderInfo.pSubpasses=&subpass; renderInfo.dependencyCount=1; renderInfo.pDependencies=&dependency;
    VkRenderPass renderPass{};
    Check(vkCreateRenderPass(host.device(), &renderInfo, nullptr, &renderPass), "create render pass");
    const auto imageView=host.currentImageView();
    VkFramebufferCreateInfo framebufferInfo{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    framebufferInfo.renderPass=renderPass; framebufferInfo.attachmentCount=1; framebufferInfo.pAttachments=&imageView;
    framebufferInfo.width=host.extent().width; framebufferInfo.height=host.extent().height; framebufferInfo.layers=1;
    VkFramebuffer framebuffer{};
    const auto framebufferResult=vkCreateFramebuffer(host.device(), &framebufferInfo, nullptr, &framebuffer);
    if (framebufferResult != VK_SUCCESS) { vkDestroyRenderPass(host.device(), renderPass, nullptr); Check(framebufferResult, "create framebuffer"); }
    VkClearValue clear{}; clear.color.float32[0]=0.1f; clear.color.float32[1]=0.2f; clear.color.float32[2]=0.3f; clear.color.float32[3]=1.0f;
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; begin.renderPass=renderPass; begin.framebuffer=framebuffer;
    begin.renderArea.extent=host.extent(); begin.clearValueCount=1; begin.pClearValues=&clear;
    vkCmdBeginRenderPass(host.commandBuffer(), &begin, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(host.commandBuffer());
    host.SubmitAndPresent();
    host.WaitIdle();
    vkDestroyFramebuffer(host.device(), framebuffer, nullptr);
    vkDestroyRenderPass(host.device(), renderPass, nullptr);
}
}
