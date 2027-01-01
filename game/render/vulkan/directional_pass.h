#pragma once
#include "render/vulkan/directional_frame.h"
#include "render/vulkan/vulkan_host.h"
namespace pal4::portable {struct RenderCamera;}
namespace pal4::vulkan {
namespace surface {struct Block;}
class DirectionalPass {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    DirectionalPass();
    ~DirectionalPass();
    bool drawSurface(Host&,VkDescriptorSetLayout,VkRenderPass,VkSampleCountFlagBits,
                     const VkDescriptorSet*,const surface::Block&,unsigned cull,bool opaque,bool fringe,
                     std::uint32_t count,std::uint32_t first)noexcept;
    bool draw(Host&,DirectionalFrame&,VkDescriptorSetLayout,VkRenderPass,VkSampleCountFlagBits,
              unsigned cull,std::uint32_t count,std::uint32_t first,const portable::RenderCamera* bounceCamera=nullptr)noexcept;
};
}
