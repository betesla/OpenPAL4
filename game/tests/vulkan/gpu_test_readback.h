#pragma once

#include "../../render/vulkan/vulkan_host.h"
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace pal4::vulkan {
inline void CheckReadback(bool condition, const char* operation) {
    if (!condition) throw std::runtime_error(operation);
}

struct GpuTestReadback {
    Host& host;
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    explicit GpuTestReadback(Host& owner) : host(owner) {}

    ~GpuTestReadback() {
        if (buffer) vkDestroyBuffer(host.device(), buffer, nullptr);
        if (memory) vkFreeMemory(host.device(), memory, nullptr);
    }

    void Allocate() {
        const auto extent = host.extent();
        VkBufferCreateInfo create{};
        create.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        create.size = VkDeviceSize(extent.width) * extent.height * 4;
        create.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        CheckReadback(vkCreateBuffer(host.device(), &create, nullptr, &buffer) == VK_SUCCESS, "create swapchain readback buffer");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(host.device(), buffer, &requirements);
        VkPhysicalDeviceMemoryProperties properties{};
        vkGetPhysicalDeviceMemoryProperties(host.physicalDevice(), &properties);
        constexpr auto flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        std::uint32_t type = 0;
        for (; type < properties.memoryTypeCount; ++type)
            if ((requirements.memoryTypeBits & (1u << type)) &&
                (properties.memoryTypes[type].propertyFlags & flags) == flags) break;
        CheckReadback(type < properties.memoryTypeCount, "find coherent swapchain readback memory");
        VkMemoryAllocateInfo allocate{};
        allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocate.allocationSize = requirements.size;
        allocate.memoryTypeIndex = type;
        CheckReadback(vkAllocateMemory(host.device(), &allocate, nullptr, &memory) == VK_SUCCESS, "allocate swapchain readback memory");
        CheckReadback(vkBindBufferMemory(host.device(), buffer, memory, 0) == VK_SUCCESS, "bind swapchain readback memory");
    }

    void Record() {
        const auto command = host.commandBuffer();
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = host.currentImage();
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        const auto extent = host.extent();
        copy.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(command, host.currentImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    // Reads top-down RGB after presentation and an explicit host wait.
    std::vector<std::uint8_t> ReadRgb() const {
        const auto format = host.format();
        const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
        const bool rgba = format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB;
        CheckReadback(bgra || rgba, "unsupported swapchain readback pixel format");
        const auto count = std::size_t(host.extent().width) * host.extent().height;
        std::vector<std::uint8_t> pixels(count * 3);
        void* data{};
        CheckReadback(vkMapMemory(host.device(), memory, 0, VK_WHOLE_SIZE, 0, &data) == VK_SUCCESS, "map swapchain readback");
        const auto* source = static_cast<const std::uint8_t*>(data);
        for (std::size_t i = 0; i < count; ++i) {
            pixels[i * 3] = source[i * 4 + (bgra ? 2 : 0)];
            pixels[i * 3 + 1] = source[i * 4 + 1];
            pixels[i * 3 + 2] = source[i * 4 + (bgra ? 0 : 2)];
        }
        vkUnmapMemory(host.device(), memory);
        return pixels;
    }
};
}
