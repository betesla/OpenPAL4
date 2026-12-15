#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <functional>
// Uses the caller's idle graphics queue and command pool.
void RunOffscreenDraw(VkInstance, VkPhysicalDevice, VkDevice, VkQueue, VkCommandPool,
                      const std::function<void(VkImage, uint32_t)>& present = {});
