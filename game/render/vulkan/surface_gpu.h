#pragma once
#include "render/vulkan/ray_query_device.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <locale>
#include <ostream>
#include <sstream>
#include <vector>
#include <type_traits>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace pal4::vulkan::gpu {
// Injection point for the host contract test. No fake Vulkan device is used in production.
struct Calls {
    PFN_vkCreateDevice createDevice=vkCreateDevice;
    PFN_vkDestroyDevice destroyDevice=vkDestroyDevice;
    PFN_vkEnumerateDeviceExtensionProperties enumerate=vkEnumerateDeviceExtensionProperties;
    PFN_vkGetPhysicalDeviceMemoryProperties heaps=vkGetPhysicalDeviceMemoryProperties;
    PFN_vkGetPhysicalDeviceFormatProperties format=vkGetPhysicalDeviceFormatProperties;
    PFN_vkGetInstanceProcAddr instanceProc=vkGetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr deviceProc=vkGetDeviceProcAddr;
};
inline bool enabled(const char* name) noexcept {
#ifdef _MSC_VER
    char flag[8]{};std::size_t size{};
    return getenv_s(&size,flag,sizeof(flag),name)==0 && !std::strcmp(flag,"1");
#else
    const auto* flag=std::getenv(name);
    return flag && !std::strcmp(flag,"1");
#endif
}

#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
struct Chain {
    VkPhysicalDeviceRayQueryFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR structure{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceBufferDeviceAddressFeaturesKHR buffer{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES_KHR};
    Chain(){
        buffer.pNext=&structure;structure.pNext=&ray;
        buffer.bufferDeviceAddress=structure.accelerationStructure=ray.rayQuery=VK_TRUE;
    }
    Chain(const Chain&)=delete;
    bool supported(const Calls& calls,VkInstance instance,VkPhysicalDevice physical,RayQueryDevice& out){
        auto features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(
            calls.instanceProc(instance,"vkGetPhysicalDeviceFeatures2"));
        auto properties=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
            calls.instanceProc(instance,"vkGetPhysicalDeviceProperties2"));
        if(!features || !properties)return false;
        buffer.bufferDeviceAddress=structure.accelerationStructure=ray.rayQuery=VK_FALSE;
        VkPhysicalDeviceFeatures2 available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        available.pNext=&buffer;features(physical,&available);
        if(!buffer.bufferDeviceAddress || !structure.accelerationStructure || !ray.rayQuery)return false;
        VkFormatProperties format{};
        calls.format(physical,VK_FORMAT_R32G32B32_SFLOAT,&format);
        if(!(format.bufferFeatures&VK_FORMAT_FEATURE_ACCELERATION_STRUCTURE_VERTEX_BUFFER_BIT_KHR))return false;
        VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        props.pNext=&limits;properties(physical,&props);
        out.scratchAlignment=limits.minAccelerationStructureScratchOffsetAlignment;
        out.maxInstances=limits.maxInstanceCount;out.maxPrimitives=limits.maxPrimitiveCount;
        out.maxGeometries=limits.maxGeometryCount;
        return out.scratchAlignment && out.maxInstances && out.maxPrimitives && out.maxGeometries &&
               limits.maxPerStageDescriptorAccelerationStructures && limits.maxDescriptorSetAccelerationStructures;
    }
};
inline bool bind(const Calls& calls,VkDevice device,RayQueryDevice& table){
    auto load=[&](auto& fn,const char* name){
        fn=reinterpret_cast<std::remove_reference_t<decltype(fn)>>(calls.deviceProc(device,name));
    };
    load(table.bufferAddress,table.core12?"vkGetBufferDeviceAddress":"vkGetBufferDeviceAddressKHR");
    load(table.create,"vkCreateAccelerationStructureKHR");
    load(table.destroy,"vkDestroyAccelerationStructureKHR");
    load(table.sizes,"vkGetAccelerationStructureBuildSizesKHR");
    load(table.build,"vkCmdBuildAccelerationStructuresKHR");
    load(table.address,"vkGetAccelerationStructureDeviceAddressKHR");
    return table.complete();
}
#endif

class SurfaceGpu {
    RayQueryDevice table{};
    SurfaceGpuSample data{};
    VkPhysicalDevice physical{};
    bool ready{};
#if defined(VK_EXT_memory_budget)
    PFN_vkGetPhysicalDeviceMemoryProperties2 memory{};
#endif
public:
    bool diagnostics{};
    const RayQueryDevice* ray()const noexcept{return ready?&table:nullptr;}

    VkResult create(VkInstance instance,VkPhysicalDevice gpu,const VkPhysicalDeviceProperties& props,
                    std::uint32_t appVersion,const VkDeviceCreateInfo& original,VkDevice& device,
                    bool request,bool stats,const Calls& calls=Calls{}){
        diagnostics=stats || request;
        if(!diagnostics)return calls.createDevice(gpu,&original,nullptr,&device);
        physical=gpu;
        data.api=std::min(appVersion,props.apiVersion);data.vendor=props.vendorID;data.device=props.deviceID;
        VkPhysicalDeviceMemoryProperties heaps{};
        calls.heaps(physical,&heaps);
        summarize(data,heaps,nullptr,nullptr);
        if(data.api<VK_API_VERSION_1_1){
            if(request)data.rayStatus="requires-vulkan-1.1";
            return calls.createDevice(gpu,&original,nullptr,&device);
        }
        std::uint32_t n{};
        if(calls.enumerate(gpu,nullptr,&n,nullptr)!=VK_SUCCESS)n=0;
        std::vector<VkExtensionProperties> extensions(n);
        if(n && calls.enumerate(gpu,nullptr,&n,extensions.data())!=VK_SUCCESS)n=0;
        auto has=[&](const char* name){
            for(unsigned i=0;i<n;++i)if(!std::strcmp(name,extensions[i].extensionName))return true;
            return false;
        };
        OptionalFeatures want{};
#if defined(VK_EXT_memory_budget)
        auto query=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
            calls.instanceProc(instance,"vkGetPhysicalDeviceMemoryProperties2"));
        want.budget=query && has(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
#endif
        if(request){
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
            table.core12=data.api>=VK_API_VERSION_1_2;
            if(auto missing=missingDependency(table.core12,has))data.rayStatus=missing;
            else if(!Chain{}.supported(calls,instance,gpu,table))data.rayStatus="features-format-or-limits";
            else want.ray=true;
#else
            data.rayStatus="unsupported-headers";
#endif
        }
        return negotiate(want,[&](OptionalFeatures attempt)->VkResult{
            if(!attempt.budget && !attempt.ray)return calls.createDevice(gpu,&original,nullptr,&device);
            auto info=original;
            std::vector<const char*> names(info.ppEnabledExtensionNames,
                                           info.ppEnabledExtensionNames+info.enabledExtensionCount);
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
            // Do not enable any optional features returned by the probe.
            Chain enabledFeatures;
            if(attempt.ray){
                names.insert(names.end(),rayDependencies.begin(),rayDependencies.begin()+dependencyCount(table.core12));
                info.pNext=&enabledFeatures.buffer;
            }
#endif
#if defined(VK_EXT_memory_budget)
            if(attempt.budget)names.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
#endif
            info.enabledExtensionCount=static_cast<std::uint32_t>(names.size());
            info.ppEnabledExtensionNames=names.data();
            VkDevice candidate{};
            auto result=calls.createDevice(gpu,&info,nullptr,&candidate);
            if(result!=VK_SUCCESS){
                if(attempt.ray)data.rayStatus="device-create-rejected";
                return result;
            }
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
            if(attempt.ray){
                if(!bind(calls,candidate,table)){
                    calls.destroyDevice(candidate,nullptr);
                    data.rayStatus="device-functions-missing";
                    return VK_ERROR_FEATURE_NOT_PRESENT;
                }
                data.rayStatus="ready";ready=true;
            }
#endif
#if defined(VK_EXT_memory_budget)
            if(attempt.budget)table.memoryQuery=memory=query;
#endif
            device=candidate;return VK_SUCCESS;
        });
    }

    SurfaceGpuSample sample(std::uint64_t seq,bool supported,bool valid,double ms)const noexcept {
        auto result=data;
        result.sceneSequence=seq;result.timestampSupported=supported;
        result.timestampValid=valid;result.sceneMs=ms;
#if defined(VK_EXT_memory_budget)
        if(memory){
            VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
            VkPhysicalDeviceMemoryProperties2 heaps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            heaps.pNext=&budget;memory(physical,&heaps);
            summarize(result,heaps.memoryProperties,budget.heapUsage,budget.heapBudget);
        }
#endif
        return result;
    }
};

inline void write(std::ostream& stream,const SurfaceGpuSample& s){
    std::ostringstream o;o.imbue(std::locale::classic());
    o<<"{\"schema\":1,\"vendor\":"<<s.vendor<<",\"device\":"<<s.device<<",\"api\":"<<s.api
     <<",\"rayQueryDevice\":\""<<s.rayStatus<<"\",\"sceneSequence\":"<<s.sceneSequence
     <<",\"timestamps\":"<<int(s.timestampSupported)<<",\"sceneGpuMs\":";
    if(s.timestampValid)o<<s.sceneMs;else o<<"null";
    o<<",\"deviceLocalHeapBytes\":"<<s.deviceLocalBytes<<",\"estimatedUsageBytes\":";
    if(s.budgetValid)o<<s.usageBytes;else o<<"null";
    o<<",\"budgetBytes\":";
    if(s.budgetValid)o<<s.budgetBytes;else o<<"null";
    stream<<o.str()<<'}';
}
inline void trace(const SurfaceGpuSample& sample) noexcept {
    try {
        std::ostringstream out;write(out,sample);
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_INFO,"PAL4","surface-gpu %s",out.str().c_str());
#else
        std::fprintf(stderr,"surface-gpu %s\n",out.str().c_str());
#endif
    }catch(...){/* diagnostics must not affect presentation */}
}
}
