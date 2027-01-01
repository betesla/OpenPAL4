#pragma once
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <string_view>

namespace pal4::vulkan {

// Borrowed from a single live logical device. An enabled feature is NOT a
// rendered effect. A scene pass must separately supply geometry and shaders.
struct RayQueryDevice {
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
    PFN_vkGetBufferDeviceAddressKHR bufferAddress{};
    PFN_vkCreateAccelerationStructureKHR create{};
    PFN_vkDestroyAccelerationStructureKHR destroy{};
    PFN_vkGetAccelerationStructureBuildSizesKHR sizes{};
    PFN_vkCmdBuildAccelerationStructuresKHR build{};
    PFN_vkGetAccelerationStructureDeviceAddressKHR address{};
    bool complete() const noexcept {
        return bufferAddress && create && destroy && sizes && build && address;
    }
#endif
    std::uint64_t maxInstances{},maxPrimitives{},maxGeometries{};
    std::uint32_t scratchAlignment{};
    bool core12{};
    // Render-thread accounting includes allocations in older, in-flight slots.
    mutable std::array<std::uint64_t,VK_MAX_MEMORY_HEAPS> heapBytes{};
    mutable std::uint64_t sceneBytes{};
#ifdef VK_EXT_memory_budget
    PFN_vkGetPhysicalDeviceMemoryProperties2 memoryQuery{};
#endif
};

struct SurfaceGpuSample {
    const char* rayStatus{"disabled"};
    std::uint32_t vendor{},device{},api{};
    std::uint64_t sceneSequence{},deviceLocalBytes{},usageBytes{},budgetBytes{};
    double sceneMs{};
    bool budgetValid{},timestampSupported{},timestampValid{};
};

namespace gpu {
// Vulkan 1.2 promotes the BDA, descriptor indexing, SPIR-V 1.4 and
// float-controls extension dependencies. Do not assume this with a 1.1 app.
inline constexpr std::array<const char*,7> rayDependencies{
    "VK_KHR_deferred_host_operations","VK_KHR_acceleration_structure","VK_KHR_ray_query",
    "VK_KHR_buffer_device_address","VK_EXT_descriptor_indexing",
    "VK_KHR_spirv_1_4","VK_KHR_shader_float_controls"};
inline constexpr unsigned dependencyCount(bool promoted) noexcept {return promoted?3u:7u;}
template<class Has>
constexpr const char* missingDependency(bool promoted,Has has) {
    for(unsigned i=0;i<dependencyCount(promoted);++i)
        if(!has(rayDependencies[i]))return rayDependencies[i];
    return nullptr;
}
struct OptionalFeatures {
    bool ray{},budget{};
};
// Retain the original device creation as the terminal fallback, including
// its platform extensions, legacy features and selected graphics queue.
template<class Attempt>
VkResult negotiate(OptionalFeatures want,Attempt attempt){
    if(want.ray){
        if(attempt(want)==VK_SUCCESS)return VK_SUCCESS;
        if(want.budget && attempt(OptionalFeatures{true,false})==VK_SUCCESS)return VK_SUCCESS;
    }
    if(want.budget && attempt(OptionalFeatures{false,true})==VK_SUCCESS)return VK_SUCCESS;
    return attempt(OptionalFeatures{});
}
inline double milliseconds(std::uint64_t start,std::uint64_t end,std::uint64_t mask,double ns) noexcept{
    return double((end-start)&mask)*ns/1e6;
}
inline void summarize(SurfaceGpuSample& s,const VkPhysicalDeviceMemoryProperties& m,
                      const VkDeviceSize* usage,const VkDeviceSize* budget) noexcept {
    s.deviceLocalBytes=s.usageBytes=s.budgetBytes=0;
    s.budgetValid=usage && budget;
    for(std::uint32_t i=0;i<m.memoryHeapCount;++i){
        const auto& heap=m.memoryHeaps[i];
        if(!(heap.flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT))continue;
        s.deviceLocalBytes+=heap.size;
        if(usage && budget){
            s.usageBytes+=usage[i];s.budgetBytes+=budget[i];
            if(!budget[i])s.budgetValid=false;
        }
    }
    if(!s.deviceLocalBytes)s.budgetValid=false;
}
}
}
