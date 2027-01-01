#pragma once
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <span>

inline constexpr uint32_t extent = 64;
using Pixels = std::array<uint8_t, extent * extent * 4>;

// A single offscreen queue. Every dispatch is retired before its resources
// can be replaced, so the probe needs neither a surface nor a frame loop.
class Gpu {
public:
    Gpu() = default;
    ~Gpu();
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;
    void open();
    void install(std::span<const uint32_t> words);
    Pixels draw(uint32_t frame);
    VkPhysicalDeviceProperties info{};
private:
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{};
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory imageMemory{}, readMemory{};
    VkBuffer readback{};
    VkDescriptorSetLayout setLayout{};
    VkDescriptorPool descriptors{};
    VkDescriptorSet set{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkCommandPool commands{};
    VkDeviceMemory allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags flags);
};
