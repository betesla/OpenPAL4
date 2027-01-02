#include "vulkan_dispatch.h"
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <cstdint>
#include <stdexcept>
extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance,const char*);
namespace {
std::atomic<VkInstance> instance{}; std::atomic<VkDevice> device{}; std::mutex binding;
std::atomic<std::uint64_t> generation{1};
struct DispatchCache {std::atomic<std::uint64_t> generation{0};std::atomic<PFN_vkVoidFunction> function{};};
// A VulkanHost must outlive all renderer calls. A new host gets a fresh
// generation; cached driver entry points are never reused across bindings.
template<class T>T Resolve(const char* name,bool isDevice,DispatchCache& cache){
 const auto current=generation.load(std::memory_order_acquire);
 if(cache.generation.load(std::memory_order_acquire)==current){
  const auto p=cache.function.load(std::memory_order_relaxed);if(p)return reinterpret_cast<T>(p);
 }
 std::lock_guard<std::mutex> lock(binding);
 const auto i=instance.load(std::memory_order_relaxed);const auto d=device.load(std::memory_order_relaxed);
 if(!i || (isDevice && !d))std::abort();
 PFN_vkVoidFunction p{};
 if(isDevice){auto get=reinterpret_cast<PFN_vkGetDeviceProcAddr>(vkGetInstanceProcAddr(i,"vkGetDeviceProcAddr"));if(get)p=get(d,name);}
 else p=vkGetInstanceProcAddr(i,name);
 if(!p)std::abort();cache.function.store(p,std::memory_order_relaxed);
 cache.generation.store(generation.load(std::memory_order_relaxed),std::memory_order_release);
 return reinterpret_cast<T>(p);
}
}
namespace pal4::switch_game {
void BindVulkanDispatch(VkInstance i,VkDevice d){std::lock_guard<std::mutex> lock(binding);if(!i||!d||instance.load())throw std::logic_error("Vulkan dispatch already bound or invalid");device.store(d);instance.store(i);generation.fetch_add(1,std::memory_order_release);}
void UnbindVulkanDispatch(VkInstance i,VkDevice d) noexcept{std::lock_guard<std::mutex> lock(binding);if(instance.load()==i && device.load()==d){instance.store(VK_NULL_HANDLE);device.store(VK_NULL_HANDLE);generation.fetch_add(1,std::memory_order_release);}}
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkAllocateCommandBuffers(VkDevice                                    device,
    const VkCommandBufferAllocateInfo*          pAllocateInfo,
    VkCommandBuffer*                            pCommandBuffers) {
    static DispatchCache cache;
    return Resolve<PFN_vkAllocateCommandBuffers>("vkAllocateCommandBuffers",true,cache)(device, pAllocateInfo, pCommandBuffers);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkAllocateDescriptorSets(VkDevice                                    device,
    const VkDescriptorSetAllocateInfo*          pAllocateInfo,
    VkDescriptorSet*                            pDescriptorSets) {
    static DispatchCache cache;
    return Resolve<PFN_vkAllocateDescriptorSets>("vkAllocateDescriptorSets",true,cache)(device, pAllocateInfo, pDescriptorSets);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkAllocateMemory(VkDevice                                    device,
    const VkMemoryAllocateInfo*                 pAllocateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkDeviceMemory*                             pMemory) {
    static DispatchCache cache;
    return Resolve<PFN_vkAllocateMemory>("vkAllocateMemory",true,cache)(device, pAllocateInfo, pAllocator, pMemory);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(VkCommandBuffer                             commandBuffer,
    const VkCommandBufferBeginInfo*             pBeginInfo) {
    static DispatchCache cache;
    return Resolve<PFN_vkBeginCommandBuffer>("vkBeginCommandBuffer",true,cache)(commandBuffer, pBeginInfo);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkBindBufferMemory(VkDevice                                    device,
    VkBuffer                                    buffer,
    VkDeviceMemory                              memory,
    VkDeviceSize                                memoryOffset) {
    static DispatchCache cache;
    return Resolve<PFN_vkBindBufferMemory>("vkBindBufferMemory",true,cache)(device, buffer, memory, memoryOffset);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkBindImageMemory(VkDevice                                    device,
    VkImage                                     image,
    VkDeviceMemory                              memory,
    VkDeviceSize                                memoryOffset) {
    static DispatchCache cache;
    return Resolve<PFN_vkBindImageMemory>("vkBindImageMemory",true,cache)(device, image, memory, memoryOffset);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBeginRenderPass(VkCommandBuffer                             commandBuffer,
    const VkRenderPassBeginInfo*                pRenderPassBegin,
    VkSubpassContents                           contents) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBeginRenderPass>("vkCmdBeginRenderPass",true,cache)(commandBuffer, pRenderPassBegin, contents);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBindDescriptorSets(VkCommandBuffer                             commandBuffer,
    VkPipelineBindPoint                         pipelineBindPoint,
    VkPipelineLayout                            layout,
    uint32_t                                    firstSet,
    uint32_t                                    descriptorSetCount,
    const VkDescriptorSet*                      pDescriptorSets,
    uint32_t                                    dynamicOffsetCount,
    const uint32_t*                             pDynamicOffsets) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBindDescriptorSets>("vkCmdBindDescriptorSets",true,cache)(commandBuffer, pipelineBindPoint, layout, firstSet, descriptorSetCount, pDescriptorSets, dynamicOffsetCount, pDynamicOffsets);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBindIndexBuffer(VkCommandBuffer                             commandBuffer,
    VkBuffer                                    buffer,
    VkDeviceSize                                offset,
    VkIndexType                                 indexType) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBindIndexBuffer>("vkCmdBindIndexBuffer",true,cache)(commandBuffer, buffer, offset, indexType);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBindPipeline(VkCommandBuffer                             commandBuffer,
    VkPipelineBindPoint                         pipelineBindPoint,
    VkPipeline                                  pipeline) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBindPipeline>("vkCmdBindPipeline",true,cache)(commandBuffer, pipelineBindPoint, pipeline);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBindVertexBuffers(VkCommandBuffer                             commandBuffer,
    uint32_t                                    firstBinding,
    uint32_t                                    bindingCount,
    const VkBuffer*                             pBuffers,
    const VkDeviceSize*                         pOffsets) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBindVertexBuffers>("vkCmdBindVertexBuffers",true,cache)(commandBuffer, firstBinding, bindingCount, pBuffers, pOffsets);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdBlitImage(VkCommandBuffer                             commandBuffer,
    VkImage                                     srcImage,
    VkImageLayout                               srcImageLayout,
    VkImage                                     dstImage,
    VkImageLayout                               dstImageLayout,
    uint32_t                                    regionCount,
    const VkImageBlit*                          pRegions,
    VkFilter                                    filter) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdBlitImage>("vkCmdBlitImage",true,cache)(commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions, filter);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdCopyBufferToImage(VkCommandBuffer                             commandBuffer,
    VkBuffer                                    srcBuffer,
    VkImage                                     dstImage,
    VkImageLayout                               dstImageLayout,
    uint32_t                                    regionCount,
    const VkBufferImageCopy*                    pRegions) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdCopyBufferToImage>("vkCmdCopyBufferToImage",true,cache)(commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdCopyImage(VkCommandBuffer commandBuffer,
    VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage, VkImageLayout dstImageLayout,
    uint32_t regionCount, const VkImageCopy* pRegions) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdCopyImage>("vkCmdCopyImage",true,cache)(commandBuffer,srcImage,srcImageLayout,
        dstImage,dstImageLayout,regionCount,pRegions);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdCopyImageToBuffer(VkCommandBuffer                             commandBuffer,
    VkImage                                     srcImage,
    VkImageLayout                               srcImageLayout,
    VkBuffer                                    dstBuffer,
    uint32_t                                    regionCount,
    const VkBufferImageCopy*                    pRegions) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdCopyImageToBuffer>("vkCmdCopyImageToBuffer",true,cache)(commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, pRegions);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdDispatch(VkCommandBuffer                             commandBuffer,
    uint32_t                                    groupCountX,
    uint32_t                                    groupCountY,
    uint32_t                                    groupCountZ) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdDispatch>("vkCmdDispatch",true,cache)(commandBuffer, groupCountX, groupCountY, groupCountZ);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdDraw(VkCommandBuffer commandBuffer,
    uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdDraw>("vkCmdDraw",true,cache)(commandBuffer, vertexCount, instanceCount, firstVertex, firstInstance);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdDrawIndexed(VkCommandBuffer                             commandBuffer,
    uint32_t                                    indexCount,
    uint32_t                                    instanceCount,
    uint32_t                                    firstIndex,
    int32_t                                     vertexOffset,
    uint32_t                                    firstInstance) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdDrawIndexed>("vkCmdDrawIndexed",true,cache)(commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdEndRenderPass(VkCommandBuffer                             commandBuffer) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdEndRenderPass>("vkCmdEndRenderPass",true,cache)(commandBuffer);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(VkCommandBuffer                             commandBuffer,
    VkPipelineStageFlags                        srcStageMask,
    VkPipelineStageFlags                        dstStageMask,
    VkDependencyFlags                           dependencyFlags,
    uint32_t                                    memoryBarrierCount,
    const VkMemoryBarrier*                      pMemoryBarriers,
    uint32_t                                    bufferMemoryBarrierCount,
    const VkBufferMemoryBarrier*                pBufferMemoryBarriers,
    uint32_t                                    imageMemoryBarrierCount,
    const VkImageMemoryBarrier*                 pImageMemoryBarriers) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdPipelineBarrier>("vkCmdPipelineBarrier",true,cache)(commandBuffer, srcStageMask, dstStageMask, dependencyFlags, memoryBarrierCount, pMemoryBarriers, bufferMemoryBarrierCount, pBufferMemoryBarriers, imageMemoryBarrierCount, pImageMemoryBarriers);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdPushConstants(VkCommandBuffer                             commandBuffer,
    VkPipelineLayout                            layout,
    VkShaderStageFlags                          stageFlags,
    uint32_t                                    offset,
    uint32_t                                    size,
    const void*                                 pValues) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdPushConstants>("vkCmdPushConstants",true,cache)(commandBuffer, layout, stageFlags, offset, size, pValues);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdSetScissor(VkCommandBuffer                             commandBuffer,
    uint32_t                                    firstScissor,
    uint32_t                                    scissorCount,
    const VkRect2D*                             pScissors) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdSetScissor>("vkCmdSetScissor",true,cache)(commandBuffer, firstScissor, scissorCount, pScissors);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkCmdSetViewport(VkCommandBuffer                             commandBuffer,
    uint32_t                                    firstViewport,
    uint32_t                                    viewportCount,
    const VkViewport*                           pViewports) {
    static DispatchCache cache;
    Resolve<PFN_vkCmdSetViewport>("vkCmdSetViewport",true,cache)(commandBuffer, firstViewport, viewportCount, pViewports);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(VkDevice                                    device,
    const VkBufferCreateInfo*                   pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkBuffer*                                   pBuffer) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateBuffer>("vkCreateBuffer",true,cache)(device, pCreateInfo, pAllocator, pBuffer);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateCommandPool(VkDevice                                    device,
    const VkCommandPoolCreateInfo*              pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkCommandPool*                              pCommandPool) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateCommandPool>("vkCreateCommandPool",true,cache)(device, pCreateInfo, pAllocator, pCommandPool);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateComputePipelines(VkDevice                                    device,
    VkPipelineCache                             pipelineCache,
    uint32_t                                    createInfoCount,
    const VkComputePipelineCreateInfo*          pCreateInfos,
    const VkAllocationCallbacks*                pAllocator,
    VkPipeline*                                 pPipelines) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateComputePipelines>("vkCreateComputePipelines",true,cache)(device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorPool(VkDevice                                    device,
    const VkDescriptorPoolCreateInfo*           pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkDescriptorPool*                           pDescriptorPool) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateDescriptorPool>("vkCreateDescriptorPool",true,cache)(device, pCreateInfo, pAllocator, pDescriptorPool);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorSetLayout(VkDevice                                    device,
    const VkDescriptorSetLayoutCreateInfo*      pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkDescriptorSetLayout*                      pSetLayout) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateDescriptorSetLayout>("vkCreateDescriptorSetLayout",true,cache)(device, pCreateInfo, pAllocator, pSetLayout);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateFence(VkDevice                                    device,
    const VkFenceCreateInfo*                    pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkFence*                                    pFence) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateFence>("vkCreateFence",true,cache)(device, pCreateInfo, pAllocator, pFence);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateFramebuffer(VkDevice                                    device,
    const VkFramebufferCreateInfo*              pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkFramebuffer*                              pFramebuffer) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateFramebuffer>("vkCreateFramebuffer",true,cache)(device, pCreateInfo, pAllocator, pFramebuffer);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateGraphicsPipelines(VkDevice                                    device,
    VkPipelineCache                             pipelineCache,
    uint32_t                                    createInfoCount,
    const VkGraphicsPipelineCreateInfo*         pCreateInfos,
    const VkAllocationCallbacks*                pAllocator,
    VkPipeline*                                 pPipelines) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateGraphicsPipelines>("vkCreateGraphicsPipelines",true,cache)(device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateImage(VkDevice                                    device,
    const VkImageCreateInfo*                    pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkImage*                                    pImage) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateImage>("vkCreateImage",true,cache)(device, pCreateInfo, pAllocator, pImage);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateImageView(VkDevice                                    device,
    const VkImageViewCreateInfo*                pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkImageView*                                pView) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateImageView>("vkCreateImageView",true,cache)(device, pCreateInfo, pAllocator, pView);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineLayout(VkDevice                                    device,
    const VkPipelineLayoutCreateInfo*           pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkPipelineLayout*                           pPipelineLayout) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreatePipelineLayout>("vkCreatePipelineLayout",true,cache)(device, pCreateInfo, pAllocator, pPipelineLayout);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateRenderPass(VkDevice                                    device,
    const VkRenderPassCreateInfo*               pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkRenderPass*                               pRenderPass) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateRenderPass>("vkCreateRenderPass",true,cache)(device, pCreateInfo, pAllocator, pRenderPass);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateSampler(VkDevice                                    device,
    const VkSamplerCreateInfo*                  pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkSampler*                                  pSampler) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateSampler>("vkCreateSampler",true,cache)(device, pCreateInfo, pAllocator, pSampler);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateShaderModule(VkDevice                                    device,
    const VkShaderModuleCreateInfo*             pCreateInfo,
    const VkAllocationCallbacks*                pAllocator,
    VkShaderModule*                             pShaderModule) {
    static DispatchCache cache;
    return Resolve<PFN_vkCreateShaderModule>("vkCreateShaderModule",true,cache)(device, pCreateInfo, pAllocator, pShaderModule);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyBuffer(VkDevice                                    device,
    VkBuffer                                    buffer,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyBuffer>("vkDestroyBuffer",true,cache)(device, buffer, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyCommandPool(VkDevice                                    device,
    VkCommandPool                               commandPool,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyCommandPool>("vkDestroyCommandPool",true,cache)(device, commandPool, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorPool(VkDevice                                    device,
    VkDescriptorPool                            descriptorPool,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyDescriptorPool>("vkDestroyDescriptorPool",true,cache)(device, descriptorPool, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorSetLayout(VkDevice                                    device,
    VkDescriptorSetLayout                       descriptorSetLayout,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyDescriptorSetLayout>("vkDestroyDescriptorSetLayout",true,cache)(device, descriptorSetLayout, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyFence(VkDevice                                    device,
    VkFence                                     fence,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyFence>("vkDestroyFence",true,cache)(device, fence, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyFramebuffer(VkDevice                                    device,
    VkFramebuffer                               framebuffer,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyFramebuffer>("vkDestroyFramebuffer",true,cache)(device, framebuffer, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyImage(VkDevice                                    device,
    VkImage                                     image,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyImage>("vkDestroyImage",true,cache)(device, image, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyImageView(VkDevice                                    device,
    VkImageView                                 imageView,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyImageView>("vkDestroyImageView",true,cache)(device, imageView, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyPipeline(VkDevice                                    device,
    VkPipeline                                  pipeline,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyPipeline>("vkDestroyPipeline",true,cache)(device, pipeline, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineLayout(VkDevice                                    device,
    VkPipelineLayout                            pipelineLayout,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyPipelineLayout>("vkDestroyPipelineLayout",true,cache)(device, pipelineLayout, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyRenderPass(VkDevice                                    device,
    VkRenderPass                                renderPass,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyRenderPass>("vkDestroyRenderPass",true,cache)(device, renderPass, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroySampler(VkDevice                                    device,
    VkSampler                                   sampler,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroySampler>("vkDestroySampler",true,cache)(device, sampler, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyShaderModule(VkDevice                                    device,
    VkShaderModule                              shaderModule,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkDestroyShaderModule>("vkDestroyShaderModule",true,cache)(device, shaderModule, pAllocator);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer                             commandBuffer) {
    static DispatchCache cache;
    return Resolve<PFN_vkEndCommandBuffer>("vkEndCommandBuffer",true,cache)(commandBuffer);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkFreeMemory(VkDevice                                    device,
    VkDeviceMemory                              memory,
    const VkAllocationCallbacks*                pAllocator) {
    static DispatchCache cache;
    Resolve<PFN_vkFreeMemory>("vkFreeMemory",true,cache)(device, memory, pAllocator);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetBufferMemoryRequirements(VkDevice                                    device,
    VkBuffer                                    buffer,
    VkMemoryRequirements*                       pMemoryRequirements) {
    static DispatchCache cache;
    Resolve<PFN_vkGetBufferMemoryRequirements>("vkGetBufferMemoryRequirements",true,cache)(device, buffer, pMemoryRequirements);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetImageMemoryRequirements(VkDevice                                    device,
    VkImage                                     image,
    VkMemoryRequirements*                       pMemoryRequirements) {
    static DispatchCache cache;
    Resolve<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements",true,cache)(device, image, pMemoryRequirements);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetImageSubresourceLayout(VkDevice                                    device,
    VkImage                                     image,
    const VkImageSubresource*                   pSubresource,
    VkSubresourceLayout*                        pLayout) {
    static DispatchCache cache;
    Resolve<PFN_vkGetImageSubresourceLayout>("vkGetImageSubresourceLayout",true,cache)(device, image, pSubresource, pLayout);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice                            physicalDevice,
    VkFormat                                    format,
    VkFormatProperties*                         pFormatProperties) {
    static DispatchCache cache;
    Resolve<PFN_vkGetPhysicalDeviceFormatProperties>("vkGetPhysicalDeviceFormatProperties",false,cache)(physicalDevice, format, pFormatProperties);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkGetPhysicalDeviceImageFormatProperties(VkPhysicalDevice                            physicalDevice,
    VkFormat                                    format,
    VkImageType                                 type,
    VkImageTiling                               tiling,
    VkImageUsageFlags                           usage,
    VkImageCreateFlags                          flags,
    VkImageFormatProperties*                    pImageFormatProperties) {
    static DispatchCache cache;
    return Resolve<PFN_vkGetPhysicalDeviceImageFormatProperties>("vkGetPhysicalDeviceImageFormatProperties",false,cache)(physicalDevice, format, type, tiling, usage, flags, pImageFormatProperties);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice                            physicalDevice,
    VkPhysicalDeviceMemoryProperties*           pMemoryProperties) {
    static DispatchCache cache;
    Resolve<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties",false,cache)(physicalDevice, pMemoryProperties);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties(VkPhysicalDevice                            physicalDevice,
    VkPhysicalDeviceProperties*                 pProperties) {
    static DispatchCache cache;
    Resolve<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties",false,cache)(physicalDevice, pProperties);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkMapMemory(VkDevice                                    device,
    VkDeviceMemory                              memory,
    VkDeviceSize                                offset,
    VkDeviceSize                                size,
    VkMemoryMapFlags                            flags,
    void**                                      ppData) {
    static DispatchCache cache;
    return Resolve<PFN_vkMapMemory>("vkMapMemory",true,cache)(device, memory, offset, size, flags, ppData);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(VkQueue                                     queue,
    uint32_t                                    submitCount,
    const VkSubmitInfo*                         pSubmits,
    VkFence                                     fence) {
    static DispatchCache cache;
    return Resolve<PFN_vkQueueSubmit>("vkQueueSubmit",true,cache)(queue, submitCount, pSubmits, fence);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkQueueWaitIdle(VkQueue                                     queue) {
    static DispatchCache cache;
    return Resolve<PFN_vkQueueWaitIdle>("vkQueueWaitIdle",true,cache)(queue);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkResetCommandBuffer(VkCommandBuffer                             commandBuffer,
    VkCommandBufferResetFlags                   flags) {
    static DispatchCache cache;
    return Resolve<PFN_vkResetCommandBuffer>("vkResetCommandBuffer",true,cache)(commandBuffer, flags);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkResetDescriptorPool(VkDevice                                    device,
    VkDescriptorPool                            descriptorPool,
    VkDescriptorPoolResetFlags                  flags) {
    static DispatchCache cache;
    return Resolve<PFN_vkResetDescriptorPool>("vkResetDescriptorPool",true,cache)(device, descriptorPool, flags);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(VkDevice                                    device,
    uint32_t                                    fenceCount,
    const VkFence*                              pFences) {
    static DispatchCache cache;
    return Resolve<PFN_vkResetFences>("vkResetFences",true,cache)(device, fenceCount, pFences);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkUnmapMemory(VkDevice                                    device,
    VkDeviceMemory                              memory) {
    static DispatchCache cache;
    Resolve<PFN_vkUnmapMemory>("vkUnmapMemory",true,cache)(device, memory);
}
extern "C" VKAPI_ATTR void VKAPI_CALL vkUpdateDescriptorSets(VkDevice                                    device,
    uint32_t                                    descriptorWriteCount,
    const VkWriteDescriptorSet*                 pDescriptorWrites,
    uint32_t                                    descriptorCopyCount,
    const VkCopyDescriptorSet*                  pDescriptorCopies) {
    static DispatchCache cache;
    Resolve<PFN_vkUpdateDescriptorSets>("vkUpdateDescriptorSets",true,cache)(device, descriptorWriteCount, pDescriptorWrites, descriptorCopyCount, pDescriptorCopies);
}
extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice                                    device,
    uint32_t                                    fenceCount,
    const VkFence*                              pFences,
    VkBool32                                    waitAll,
    uint64_t                                    timeout) {
    static DispatchCache cache;
    return Resolve<PFN_vkWaitForFences>("vkWaitForFences",true,cache)(device, fenceCount, pFences, waitAll, timeout);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkFlushMappedMemoryRanges(VkDevice d, uint32_t count, const VkMappedMemoryRange* ranges) {
    static DispatchCache cache;
    return Resolve<PFN_vkFlushMappedMemoryRanges>("vkFlushMappedMemoryRanges",true,cache)(d,count,ranges);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkInvalidateMappedMemoryRanges(VkDevice d, uint32_t count, const VkMappedMemoryRange* ranges) {
    static DispatchCache cache;
    return Resolve<PFN_vkInvalidateMappedMemoryRanges>("vkInvalidateMappedMemoryRanges",true,cache)(d,count,ranges);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkFreeDescriptorSets(VkDevice d,VkDescriptorPool pool,uint32_t count,const VkDescriptorSet* sets) {
    static DispatchCache cache;
    return Resolve<PFN_vkFreeDescriptorSets>("vkFreeDescriptorSets",true,cache)(d,pool,count,sets);
}
