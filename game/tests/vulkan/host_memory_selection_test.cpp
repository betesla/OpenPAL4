#include "../../render/vulkan/vulkan_host_memory.h"
#include <stdexcept>
#include <iostream>
using namespace pal4::vulkan;
int main(){
 VkPhysicalDeviceMemoryProperties p{};p.memoryTypeCount=3;
 p.memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
 p.memoryTypes[1].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
 p.memoryTypes[2].propertyFlags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
 if(HostVisibleMemoryType(p,3)!=1 || HostVisibleMemoryType(p,1)!=0)throw std::runtime_error("host-visible memory preference/fallback");
 bool rejected=false;try{(void)HostVisibleMemoryType(p,4);}catch(const std::runtime_error&){rejected=true;}
 if(!rejected)throw std::runtime_error("non-visible memory accepted");
 std::cout<<"Vulkan host-visible memory selection passed\n";
}
