#pragma once

#include "vulkan_host.h"

#include <switch.h>
#include <algorithm>
#include <cstring>
#include <ostream>
#include <vector>

namespace pal4::switch_game {

// A read-only report for the actual launch mode and Vulkan physical device.
// Heap sizes, live driver budgets and the process limit measure different things.
class ResourceLimitsReport {
public:
    explicit ResourceLimitsReport(const VulkanHost& host):physical_(host.physicalDevice()) {
        vkGetPhysicalDeviceProperties(physical_,&deviceProperties_);
        vkGetPhysicalDeviceMemoryProperties(physical_,&memoryProperties_);
        const auto enumerate=reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
            vkGetInstanceProcAddr(host.instance(),"vkEnumerateDeviceExtensionProperties"));
        std::uint32_t count{};
        if(!enumerate || enumerate(physical_,nullptr,&count,nullptr)!=VK_SUCCESS)return;
        std::vector<VkExtensionProperties> extensions(count);
        if(enumerate(physical_,nullptr,&count,extensions.data())!=VK_SUCCESS)return;
        const bool hasBudget=std::any_of(extensions.begin(),extensions.end(),[](const auto& extension){
            return std::strcmp(extension.extensionName,VK_EXT_MEMORY_BUDGET_EXTENSION_NAME)==0;
        });
        if(hasBudget)queryBudget_=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
            vkGetInstanceProcAddr(host.instance(),"vkGetPhysicalDeviceMemoryProperties2"));
    }

    void Write(std::ostream& out) const {
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
        if(queryBudget_){
            VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            properties.pNext=&budget;
            queryBudget_(physical_,&properties);
        }
        const auto processInfo=[&](InfoType item){
            std::uint64_t value{};
            if(R_SUCCEEDED(svcGetInfo(&value,item,CUR_PROCESS_HANDLE,0)))out<<value;
            else out<<"null";
        };
        const auto& limits=deviceProperties_.limits;
        out<<"{\"applet_type\":"<<static_cast<int>(appletGetAppletType())<<",\"is_application\":";
        processInfo(InfoType_IsApplication);
        out<<",\"allowed_core_mask\":";processInfo(InfoType_CoreMask);
        s32 preferredCore{};
        u64 affinity{};
        const bool affinityKnown=R_SUCCEEDED(svcGetThreadCoreMask(&preferredCore,&affinity,CUR_THREAD_HANDLE));
        out<<",\"main_thread_core_mask\":";
        if(affinityKnown)out<<affinity;else out<<"null";
        out<<",\"main_thread_core\":"<<svcGetCurrentProcessorNumber()
           <<",\"wall_ticks\":"<<armGetSystemTick()<<",\"main_thread_ticks\":";
        u64 runningTicks{};
        if(R_SUCCEEDED(svcGetInfo(&runningTicks,InfoType_ThreadTickCount,CUR_THREAD_HANDLE,TickCountInfo_Total))
           || R_SUCCEEDED(svcGetInfo(&runningTicks,InfoType_ThreadTickCountDeprecated,CUR_THREAD_HANDLE,TickCountInfo_Total)))
            out<<runningTicks;
        else out<<"null";
        out<<",\"process_limit_bytes\":";processInfo(InfoType_TotalMemorySize);
        out<<",\"process_mapped_bytes\":";processInfo(InfoType_UsedMemorySize);
        out<<",\"max_memory_allocations\":"<<limits.maxMemoryAllocationCount
           <<",\"max_image_dimension_2d\":"<<limits.maxImageDimension2D
           <<",\"max_framebuffer_width\":"<<limits.maxFramebufferWidth
           <<",\"max_framebuffer_height\":"<<limits.maxFramebufferHeight
           <<",\"memory_budget_supported\":"<<(queryBudget_?"true":"false")<<",\"heaps\":[";
        for(std::uint32_t i=0;i<memoryProperties_.memoryHeapCount;++i){
            if(i)out<<',';
            const auto& heap=memoryProperties_.memoryHeaps[i];
            out<<"{\"size_bytes\":"<<heap.size<<",\"flags\":"<<heap.flags;
            if(queryBudget_ && budget.heapBudget[i])
                out<<",\"budget_bytes\":"<<budget.heapBudget[i]<<",\"usage_bytes\":"<<budget.heapUsage[i];
            out<<'}';
        }
        out<<"]}";
    }

private:
    VkPhysicalDevice physical_{};
    VkPhysicalDeviceProperties deviceProperties_{};
    VkPhysicalDeviceMemoryProperties memoryProperties_{};
    PFN_vkGetPhysicalDeviceMemoryProperties2 queryBudget_{};
};

} // namespace pal4::switch_game
