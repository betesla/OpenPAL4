#pragma once
#include <vulkan/vulkan.h>
namespace pal4::switch_game {
// One live VulkanHost per process. Call before shared renderer initialization;
// clear only after every renderer and device object is retired.
void BindVulkanDispatch(VkInstance, VkDevice);
void UnbindVulkanDispatch(VkInstance, VkDevice) noexcept;
}
