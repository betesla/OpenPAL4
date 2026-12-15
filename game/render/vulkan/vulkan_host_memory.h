#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
namespace pal4::vulkan {
inline std::uint32_t HostVisibleMemoryType(const VkPhysicalDeviceMemoryProperties& p,std::uint32_t bits){
 for(auto flags:{VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT),VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)})
  for(std::uint32_t i=0;i<p.memoryTypeCount;++i)if((bits&(1u<<i))&&(p.memoryTypes[i].propertyFlags&flags)==flags)return i;
 throw std::runtime_error("no host-visible Vulkan memory");
}
// All callers map the complete allocation; WHOLE_SIZE also satisfies the
// nonCoherentAtomSize alignment rule without rounding past the allocation.
inline void FlushHostMemory(VkDevice d,VkDeviceMemory m){VkMappedMemoryRange r{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};r.memory=m;r.offset=0;r.size=VK_WHOLE_SIZE;if(vkFlushMappedMemoryRanges(d,1,&r)!=VK_SUCCESS)throw std::runtime_error("Vulkan host memory flush failed");}
inline void InvalidateHostMemory(VkDevice d,VkDeviceMemory m){VkMappedMemoryRange r{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};r.memory=m;r.offset=0;r.size=VK_WHOLE_SIZE;if(vkInvalidateMappedMemoryRanges(d,1,&r)!=VK_SUCCESS)throw std::runtime_error("Vulkan host memory invalidate failed");}
}
