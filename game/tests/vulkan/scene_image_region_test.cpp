#include "../../render/vulkan/scene_image_region.h"
#include <stdexcept>

namespace {
using pal4::vulkan::capture_detail::SceneImageRegion;

void Check(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}

void Verify(VkExtent2D extent,VkRect2D area){
    const SceneImageRegion region{extent,area};
    const auto scene=region.Retain();
    Check(scene.srcOffset.x==area.offset.x && scene.srcOffset.y==area.offset.y &&
          scene.dstOffset.x==area.offset.x && scene.dstOffset.y==area.offset.y &&
          scene.extent.width==area.extent.width && scene.extent.height==area.extent.height &&
          scene.extent.depth==1 && scene.srcSubresource.layerCount==1 &&
          scene.dstSubresource.layerCount==1,"scene copy moved or cropped the active viewport");
    const auto blit=region.RetainBlit();
    for(const auto& layer:{blit.srcSubresource,blit.dstSubresource})
        Check(layer.aspectMask==VK_IMAGE_ASPECT_COLOR_BIT && layer.mipLevel==0 &&
              layer.baseArrayLayer==0 && layer.layerCount==1,"retained blit changed subresource");
    for(const auto* offsets:{blit.srcOffsets,blit.dstOffsets}){
        Check(offsets[0].x==area.offset.x && offsets[0].y==area.offset.y && offsets[0].z==0 &&
              offsets[1].x-offsets[0].x==static_cast<std::int32_t>(area.extent.width) &&
              offsets[1].y-offsets[0].y==static_cast<std::int32_t>(area.extent.height) &&
              offsets[1].z==1,"retained blit changed texel mapping");
    }
    const auto read=region.Readback();
    Check(read.imageOffset.x==area.offset.x && read.imageOffset.y==area.offset.y &&
          read.imageExtent.width==area.extent.width && read.imageExtent.height==area.extent.height &&
          read.bufferRowLength==extent.width &&
          read.bufferOffset==4*(VkDeviceSize(area.offset.y)*extent.width+area.offset.x),
          "readback must keep native stride for logical RGBA conversion");
    const auto end=read.bufferOffset+4*(VkDeviceSize(area.extent.height-1)*read.bufferRowLength+
                                       area.extent.width);
    Check(end<=4*VkDeviceSize(extent.width)*extent.height,"readback exceeds original staging buffer");
}
}

int main(){
    using pal4::vulkan::capture_detail::SceneImageMemoryTypes;
    VkPhysicalDeviceMemoryProperties types{};
    types.memoryTypeCount=4;
    types.memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    types.memoryTypes[1].propertyFlags=VK_MEMORY_PROPERTY_PROTECTED_BIT;
    types.memoryTypes[2].propertyFlags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    types.memoryTypes[3].propertyFlags=VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    const SceneImageMemoryTypes discrete(types,15),shared(types,1),unavailable(types,10);
    Check(discrete.count==2 && discrete.indices[0]==2 && discrete.indices[1]==0,"image memory preference");
    Check(shared.count==1 && shared.indices[0]==0,"shared heap fallback");
    Check(unavailable.count==0,"unsupported memory type was selected");
    constexpr VkExtent2D native{1280,720};
    using pal4::vulkan::capture_detail::SupportsSceneBlit;
    constexpr VkFormatFeatureFlags both=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT;
    constexpr auto rgba=VK_FORMAT_R8G8B8A8_UNORM;
    static_assert(SupportsSceneBlit(rgba,both|VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT,native));
    static_assert(!SupportsSceneBlit(rgba,VK_FORMAT_FEATURE_BLIT_SRC_BIT,native));
    static_assert(!SupportsSceneBlit(rgba,VK_FORMAT_FEATURE_BLIT_DST_BIT,native));
    static_assert(!SupportsSceneBlit(VK_FORMAT_B8G8R8A8_UNORM,both,native));
    static_assert(!SupportsSceneBlit(VK_FORMAT_R8G8B8A8_SRGB,both,native));
    static_assert(!SupportsSceneBlit(rgba,both,{0x80000000u,720}));
    static_assert(!SupportsSceneBlit(rgba,both,{1280,0}));
    Verify(native,{{0,0},native});
    Verify(native,{{160,0},{960,720}});
    Verify(native,{{1279,719},{1,1}});
    Verify(native,{{17,11},{101,69}});
    Verify({1024,768},{{12,13},{800,600}});
}
