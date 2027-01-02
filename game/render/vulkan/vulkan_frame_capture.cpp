#include "vulkan_host_memory.h"
#include "vulkan_frame_capture.h"
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
#include "scene_image_region.h"
#include <utility>
#endif
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
namespace pal4::vulkan {
namespace {
void Check(VkResult result,const char* what){if(result!=VK_SUCCESS)throw std::runtime_error(std::string(what)+": "+std::to_string(result));}
struct Buffer {
    Host& host;VkBuffer buffer{};VkDeviceMemory memory{};
    ~Buffer(){if(buffer)vkDestroyBuffer(host.device(),buffer,nullptr);if(memory)vkFreeMemory(host.device(),memory,nullptr);}
};
struct Mapping {
    VkDevice device;
    VkDeviceMemory memory;
    ~Mapping() { vkUnmapMemory(device, memory); }
};
VkDeviceSize CaptureSize(VkExtent2D extent, VkRect2D area, int width, int height) {
    if (!extent.width || !extent.height || width <= 0 || height <= 0 ||
        area.offset.x < 0 || area.offset.y < 0 || !area.extent.width || !area.extent.height ||
        std::uint64_t(area.offset.x) + area.extent.width > extent.width ||
        std::uint64_t(area.offset.y) + area.extent.height > extent.height)
        throw std::logic_error("invalid capture extent or viewport");
    constexpr auto maxDevice = std::numeric_limits<VkDeviceSize>::max();
    if (VkDeviceSize(extent.width) > maxDevice / 4 / extent.height ||
        std::size_t(extent.width) > std::numeric_limits<std::size_t>::max() / 4 / extent.height ||
        std::size_t(width) > std::numeric_limits<std::size_t>::max() / 4 / std::size_t(height))
        throw std::overflow_error("capture dimensions overflow");
    return VkDeviceSize(extent.width) * extent.height * 4;
}

void AllocateReadback(Buffer& readback, VkDeviceSize size, const char* createError,
                      const char* allocateError, const char* bindError) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    Check(vkCreateBuffer(readback.host.device(), &info, nullptr, &readback.buffer), createError);
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(readback.host.device(), readback.buffer, &requirements);
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(readback.host.physicalDevice(), &properties);
    std::vector<std::uint32_t> candidates;
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if ((requirements.memoryTypeBits & (1u << i)) &&
            (properties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
            candidates.push_back(i);
    }
    // Readback benefits from CPU-cached system memory. Prefer it over a
    // device-local BAR heap, even if that heap is also host-visible.
    const auto rank = [&](std::uint32_t i) {
        const auto flags = properties.memoryTypes[i].propertyFlags;
        return ((flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ? 2 : 0) +
               ((flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) ? 0 : 1);
    };
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](auto a, auto b) { return rank(a) < rank(b); });
    if (candidates.empty()) throw std::runtime_error("no host-visible capture memory type");
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    VkResult result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    for (const auto index : candidates) {
        allocation.memoryTypeIndex = index;
        result = vkAllocateMemory(readback.host.device(), &allocation, nullptr, &readback.memory);
        if (result == VK_SUCCESS) break;
        if (result != VK_ERROR_OUT_OF_DEVICE_MEMORY && result != VK_ERROR_OUT_OF_HOST_MEMORY)
            Check(result, allocateError);
    }
    if (result != VK_SUCCESS)
        throw FrameCaptureAllocationError(std::string(allocateError) + ": " + std::to_string(result));
    Check(vkBindBufferMemory(readback.host.device(), readback.buffer, readback.memory, 0), bindError);
}
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
using capture_detail::SceneImageRegion;
bool OutOfMemory(VkResult result){
    return result==VK_ERROR_OUT_OF_DEVICE_MEMORY || result==VK_ERROR_OUT_OF_HOST_MEMORY;
}
VkImageMemoryBarrier ImageBarrier(VkImage image,VkImageLayout from,VkImageLayout to,
                                  VkAccessFlags source,VkAccessFlags destination){
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask=source;barrier.dstAccessMask=destination;
    barrier.oldLayout=from;barrier.newLayout=to;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=image;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    return barrier;
}

// A capture owns its image, not the swapchain or a render texture. The latest
// submitted image stays readable on a resize or while another pass is active.
struct SceneImage {
    VkDevice device{};
    VkImage image{};
    VkDeviceMemory memory{};
    bool nearestBlit{};
    SceneImage()=default;
    SceneImage(const SceneImage&)=delete;
    SceneImage& operator=(const SceneImage&)=delete;
    ~SceneImage(){
        if(image)vkDestroyImage(device,image,nullptr);
        if(memory)vkFreeMemory(device,memory,nullptr);
    }
    bool Enable(Host& host,VkExtent2D extent,VkFormat format){
        if(image)return true;
        SceneImage pending;
        pending.device=host.device();
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType=VK_IMAGE_TYPE_2D;
        info.format=format;
        info.extent={extent.width,extent.height,1};
        info.mipLevels=info.arrayLayers=1;
        info.samples=VK_SAMPLE_COUNT_1_BIT;
        info.tiling=VK_IMAGE_TILING_OPTIMAL;
        info.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        VkImage created{};
        auto result=vkCreateImage(pending.device,&info,nullptr,&created);
        if(OutOfMemory(result))return false;
        Check(result,"create retained scene image");
        pending.image=created;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(pending.device,created,&req);
        VkPhysicalDeviceMemoryProperties memoryTypes{};
        vkGetPhysicalDeviceMemoryProperties(host.physicalDevice(),&memoryTypes);
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize=req.size;
        const capture_detail::SceneImageMemoryTypes types(memoryTypes,req.memoryTypeBits);
        for(std::uint32_t i=0;i<types.count;++i){
            allocation.memoryTypeIndex=types.indices[i];
            VkDeviceMemory allocated{};
            result=vkAllocateMemory(pending.device,&allocation,nullptr,&allocated);
            if(OutOfMemory(result))continue;
            Check(result,"allocate retained scene image");
            pending.memory=allocated;
            break;
        }
        if(!pending.memory)return false;
        result=vkBindImageMemory(pending.device,pending.image,pending.memory,0);
        if(OutOfMemory(result))return false;
        Check(result,"bind retained scene image");
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(host.physicalDevice(),format,&properties);
        nearestBlit=capture_detail::SupportsSceneBlit(format,properties.optimalTilingFeatures,extent);
        device=pending.device;
        image=std::exchange(pending.image,VkImage{});
        memory=std::exchange(pending.memory,VkDeviceMemory{});
        return true;
    }

    void Record(VkCommandBuffer command,VkImage main,const SceneImageRegion& region)const{
        constexpr auto src=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        constexpr auto dst=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        constexpr auto read=VK_ACCESS_TRANSFER_READ_BIT,write=VK_ACCESS_TRANSFER_WRITE_BIT;
        constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
        constexpr auto output=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        constexpr auto load=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkImageMemoryBarrier barriers[]{
            ImageBarrier(main,kMainImageLayout,src,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,read),
            ImageBarrier(image,VK_IMAGE_LAYOUT_UNDEFINED,dst,0,write)
        };
        vkCmdPipelineBarrier(command,output|transfer,transfer,0,0,nullptr,0,nullptr,2,barriers);
        if(nearestBlit){
            const auto blit=region.RetainBlit();
            vkCmdBlitImage(command,main,src,image,dst,1,&blit,VK_FILTER_NEAREST);
        }else{
            const auto copy=region.Retain();
            vkCmdCopyImage(command,main,src,image,dst,1,&copy);
        }
        barriers[0]=ImageBarrier(main,src,kMainImageLayout,read,load);
        barriers[1]=ImageBarrier(image,dst,src,write,read);
        vkCmdPipelineBarrier(command,transfer,transfer|output,0,0,nullptr,0,nullptr,2,barriers);
    }

    void Readback(Buffer& buffer,const SceneImageRegion& region)const{
        // LatestSceneRgba may be called inside a live UI pass. Never reuse,
        // submit or reset the primary frame command buffer here.
        auto& host=buffer.host;
        const auto queue=host.queue();
        struct Pool {
            VkDevice device;
            VkCommandPool handle;
            ~Pool(){vkDestroyCommandPool(device,handle,nullptr);}
        };
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex=host.queueFamily();
        VkCommandPool handle{};
        Check(vkCreateCommandPool(device,&poolInfo,nullptr,&handle),"create scene readback pool");
        Pool pool{device,handle};
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool=pool.handle;
        allocate.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount=1;
        VkCommandBuffer command{};
        Check(vkAllocateCommandBuffers(device,&allocate,&command),"allocate scene readback commands");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(command,&begin),"begin scene readback");
        const auto copy=region.Readback();
        vkCmdCopyImageToBuffer(command,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer.buffer,1,&copy);
        VkBufferMemoryBarrier cpu{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        cpu.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cpu.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        cpu.srcQueueFamilyIndex=cpu.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        cpu.buffer=buffer.buffer;cpu.size=VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,0,nullptr,1,&cpu,0,nullptr);
        Check(vkEndCommandBuffer(command),"end scene readback");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&command;
        Check(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"submit scene readback");
        const auto result=vkQueueWaitIdle(queue);
        if(OutOfMemory(result))host.WaitIdle(); // A successful device wait also retires this pool.
        else Check(result,"wait for scene readback");
    }
};
#endif
}
struct PendingFrameCapture::Impl {
    Host& host;VkRect2D area,outputArea;VkExtent2D extent;VkFormat format;bool bgra;int width,height;Buffer readback;bool recorded{};
    std::vector<std::uint8_t> pixels;
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    SceneImage scene;
    bool recordedImage{};
#endif
    Impl(Host& h,portable::RenderDevice& device,int w,int hgt):host(h),area(ActiveViewport(device)),outputArea(ProjectionViewport(device)),extent(h.extent()),
        format(h.format()),
        bgra(h.format()==VK_FORMAT_B8G8R8A8_UNORM||h.format()==VK_FORMAT_B8G8R8A8_SRGB),width(w),height(hgt),readback{h}{
        if(w<=0||hgt<=0||!host.currentImage())throw std::logic_error("capture requires an active swapchain frame");
        if(!bgra&&host.format()!=VK_FORMAT_R8G8B8A8_UNORM&&host.format()!=VK_FORMAT_R8G8B8A8_SRGB)throw std::logic_error("unsupported swapchain capture format");
        AllocateReadback(readback,CaptureSize(extent,area,w,hgt),"create pending capture buffer",
                         "allocate pending capture","bind pending capture");
    }
};
PendingFrameCapture::PendingFrameCapture(Host& host,portable::RenderDevice& device,int width,int height):impl_(std::make_unique<Impl>(host,device,width,height)){}
PendingFrameCapture::~PendingFrameCapture()=default;
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
bool PendingFrameCapture::SceneImageReady() const noexcept{
    const auto& s=*impl_;
    const auto extent=s.host.extent();
    return s.scene.image && s.format==s.host.format() &&
           s.extent.width==extent.width && s.extent.height==extent.height;
}
#endif
bool PendingFrameCapture::TryEnableSceneImage(){
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    auto& s=*impl_;
    if(s.recorded)throw std::logic_error("cannot change a recorded frame capture");
    return s.scene.Enable(s.host,s.extent,s.format);
#else
    return false;
#endif
}
bool PendingFrameCapture::PrepareReuse(portable::RenderDevice& device){
    auto& s=*impl_;
    const auto extent=s.host.extent();
    if(extent.width!=s.extent.width || extent.height!=s.extent.height || s.format!=s.host.format())return false;
    s.area=ActiveViewport(device);s.outputArea=ProjectionViewport(device);
    CaptureSize(s.extent,s.area,s.width,s.height);
    s.recorded=false;
    s.pixels.clear();
    return true;
}
void PendingFrameCapture::Record(bool resumeAttachments){
    auto& s=*impl_;
    if(!resumeAttachments)s.area=s.outputArea; // native scene + UI after composition
    if(s.recorded||!s.host.currentImage())throw std::logic_error("invalid pending capture record");const auto command=s.host.commandBuffer();
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    s.recordedImage=resumeAttachments && s.scene.image;
    if(s.recordedImage){
        s.scene.Record(command,s.host.currentImage(),{s.extent,s.area});
        s.recorded=true;
        return;
    }
#endif
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    barrier.oldLayout=kMainImageLayout;barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=s.host.currentImage();barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={s.extent.width,s.extent.height,1};
    vkCmdCopyImageToBuffer(command,s.host.currentImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,s.readback.buffer,1,&copy);
    VkBufferMemoryBarrier cpuRead{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    cpuRead.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cpuRead.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    cpuRead.srcQueueFamilyIndex=cpuRead.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    cpuRead.buffer=s.readback.buffer;cpuRead.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&cpuRead,0,nullptr);
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout=kMainImageLayout;
    barrier.dstAccessMask=resumeAttachments?VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT:0;
    const auto next=resumeAttachments?VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT:VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,next,0,0,nullptr,0,nullptr,1,&barrier);
    s.recorded=true;
}
std::vector<std::uint8_t> PendingFrameCapture::Complete(){
    auto& s=*impl_;if(!s.recorded)throw std::logic_error("capture was not recorded");
    if(!s.pixels.empty())return s.pixels;
    s.host.WaitIdle();
    s.pixels=ReadPixels();return s.pixels;
}
std::vector<std::uint8_t> PendingFrameCapture::ReadSubmitted(VkFence fence){
    auto& s=*impl_;
    if(!s.recorded||!fence||vkGetFenceStatus(s.host.device(),fence)!=VK_SUCCESS)
        throw std::logic_error("capture not submitted or incomplete");
    return ReadPixels();
}
std::vector<std::uint8_t> PendingFrameCapture::ReadPixels(){
    auto& s=*impl_;
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    if(s.recordedImage)s.scene.Readback(s.readback,{s.extent,s.area});
#endif
    void* mapped{};
    Check(vkMapMemory(s.host.device(),s.readback.memory,0,VK_WHOLE_SIZE,0,&mapped),"map pending capture");
    Mapping mapping{s.host.device(),s.readback.memory};
    InvalidateHostMemory(s.host.device(),s.readback.memory);
    std::vector<std::uint8_t> result(std::size_t(s.width)*s.height*4);const auto* source=static_cast<const std::uint8_t*>(mapped);
    for(int y=0;y<s.height;++y)for(int x=0;x<s.width;++x){const auto sx=std::uint32_t(s.area.offset.x)+std::uint64_t(x)*s.area.extent.width/s.width;
        const auto sy=std::uint32_t(s.area.offset.y)+std::uint64_t(y)*s.area.extent.height/s.height;const auto* in=source+(std::size_t(sy)*s.extent.width+sx)*4;
        auto* out=result.data()+(std::size_t(y)*s.width+x)*4;out[0]=in[s.bgra?2:0];out[1]=in[1];out[2]=in[s.bgra?0:2];out[3]=in[3];}
    return result;
}
std::vector<std::uint8_t> CaptureAndPresent(Host& host,portable::RenderDevice& device,int width,int height){
    if(width<=0||height<=0||!IsFrameActive(device)||!host.currentImage())throw std::logic_error("capture requires an active swapchain frame");
    // endFrame expands even a scene without UI before we read the swapchain.
    const auto area=ProjectionViewport(device);const auto extent=host.extent();const auto format=host.format();
    const bool bgra=format==VK_FORMAT_B8G8R8A8_UNORM||format==VK_FORMAT_B8G8R8A8_SRGB;
    const bool rgba=format==VK_FORMAT_R8G8B8A8_UNORM||format==VK_FORMAT_R8G8B8A8_SRGB;
    if(!bgra&&!rgba)throw std::logic_error("unsupported swapchain capture format");
    Buffer readback{host};
    AllocateReadback(readback,CaptureSize(extent,area,width,height),"create capture buffer",
                     "allocate capture memory","bind capture memory");
    std::string error;
    if(!device.endFrame(error))throw std::runtime_error(error);const auto command=host.commandBuffer();
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    barrier.oldLayout=kMainImageLayout;barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=host.currentImage();barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={extent.width,extent.height,1};
    vkCmdCopyImageToBuffer(command,host.currentImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.buffer,1,&copy);
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;barrier.dstAccessMask=0;barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.newLayout=kMainImageLayout;
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    if(!device.present(error))throw std::runtime_error(error);host.WaitIdle();void* mapped{};Check(vkMapMemory(host.device(),readback.memory,0,VK_WHOLE_SIZE,0,&mapped),"map capture memory");
    Mapping mapping{host.device(),readback.memory};
    InvalidateHostMemory(host.device(),readback.memory);
    std::vector<std::uint8_t> result(std::size_t(width)*height*4);const auto* source=static_cast<const std::uint8_t*>(mapped);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto sx=std::uint32_t(area.offset.x)+std::uint64_t(x)*area.extent.width/width;
        const auto sy=std::uint32_t(area.offset.y)+std::uint64_t(y)*area.extent.height/height;const auto* in=source+(std::size_t(sy)*extent.width+sx)*4;auto* out=result.data()+(std::size_t(y)*width+x)*4;
        out[0]=in[bgra?2:0];out[1]=in[1];out[2]=in[bgra?0:2];out[3]=in[3];}
    return result;
}
}
