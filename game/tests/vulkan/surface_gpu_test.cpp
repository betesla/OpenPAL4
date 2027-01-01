#include "surface_gpu.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace pal4::vulkan;
namespace {
void check(bool b){if(!b)throw std::runtime_error("surface GPU contract failed");}
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
struct Fake {
    bool skipControls{},noFeature{},noDispatch{},rejectRay{},denyBudget{},core{};
    unsigned calls{},destroyed{},probes{};
    std::vector<const char*> names;
};
Fake f;
VKAPI_ATTR VkResult VKAPI_CALL enumerate(VkPhysicalDevice,const char*,std::uint32_t* count,VkExtensionProperties* data){
    ++f.probes;
    if(!data){*count=static_cast<std::uint32_t>(f.names.size());return VK_SUCCESS;}
    for(unsigned i=0;i<*count;++i)std::memcpy(data[i].extensionName,f.names[i],std::strlen(f.names[i])+1);
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL format(VkPhysicalDevice,VkFormat,VkFormatProperties* v){
    v->bufferFeatures=VK_FORMAT_FEATURE_ACCELERATION_STRUCTURE_VERTEX_BUFFER_BIT_KHR;
}
VKAPI_ATTR void VKAPI_CALL heaps(VkPhysicalDevice,VkPhysicalDeviceMemoryProperties* m){
    m->memoryHeapCount=2;
    m->memoryHeaps[0]={4096,VK_MEMORY_HEAP_DEVICE_LOCAL_BIT};
    m->memoryHeaps[1]={65536,0};
}
VKAPI_ATTR void VKAPI_CALL features(VkPhysicalDevice,VkPhysicalDeviceFeatures2* output){
    auto* b=static_cast<VkPhysicalDeviceBufferDeviceAddressFeaturesKHR*>(output->pNext);
    auto* a=static_cast<VkPhysicalDeviceAccelerationStructureFeaturesKHR*>(b->pNext);
    auto* q=static_cast<VkPhysicalDeviceRayQueryFeaturesKHR*>(a->pNext);
    a->accelerationStructure=b->bufferDeviceAddress=b->bufferDeviceAddressCaptureReplay=VK_TRUE;
    q->rayQuery=!f.noFeature;
}
VKAPI_ATTR void VKAPI_CALL props(VkPhysicalDevice,VkPhysicalDeviceProperties2* output){
    auto* p=static_cast<VkPhysicalDeviceAccelerationStructurePropertiesKHR*>(output->pNext);
    p->minAccelerationStructureScratchOffsetAlignment=256;
    p->maxInstanceCount=p->maxPrimitiveCount=p->maxGeometryCount=64;
    p->maxPerStageDescriptorAccelerationStructures=p->maxDescriptorSetAccelerationStructures=1;
}
VKAPI_ATTR void VKAPI_CALL memory(VkPhysicalDevice gpu,VkPhysicalDeviceMemoryProperties2* output){
    heaps(gpu,&output->memoryProperties);
    auto* budget=static_cast<VkPhysicalDeviceMemoryBudgetPropertiesEXT*>(output->pNext);
    budget->heapUsage[0]=512;budget->heapBudget[0]=2048;budget->heapUsage[1]=16384;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL instanceFn(VkInstance,const char* s){
    if(!std::strcmp(s,"vkGetPhysicalDeviceFeatures2"))return reinterpret_cast<PFN_vkVoidFunction>(features);
    if(!std::strcmp(s,"vkGetPhysicalDeviceProperties2"))return reinterpret_cast<PFN_vkVoidFunction>(props);
    if(!std::strcmp(s,"vkGetPhysicalDeviceMemoryProperties2"))return reinterpret_cast<PFN_vkVoidFunction>(memory);
    return nullptr;
}
VKAPI_ATTR void VKAPI_CALL nothing(){}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL deviceFn(VkDevice,const char* s){
    if(f.noDispatch && !std::strcmp(s,"vkCmdBuildAccelerationStructuresKHR"))return nullptr;
    if(std::string_view(s).starts_with("vkGetBufferDeviceAddress"))
        check(!std::strcmp(s,f.core?"vkGetBufferDeviceAddress":"vkGetBufferDeviceAddressKHR"));
    return nothing; // presence only; no synthetic GPU work
}
VKAPI_ATTR void VKAPI_CALL destroy(VkDevice,const VkAllocationCallbacks*){++f.destroyed;}
VKAPI_ATTR VkResult VKAPI_CALL create(VkPhysicalDevice,const VkDeviceCreateInfo* ci,const VkAllocationCallbacks*,VkDevice*){
    ++f.calls;
    check(ci->pEnabledFeatures && ci->pEnabledFeatures->robustBufferAccess);
    check(!std::strcmp(ci->ppEnabledExtensionNames[0],VK_KHR_SWAPCHAIN_EXTENSION_NAME));
    bool withBudget=false;
    for(unsigned i=1;i<ci->enabledExtensionCount;++i){
        std::string_view key=ci->ppEnabledExtensionNames[i];
        check(std::find(f.names.begin(),f.names.end(),key)!=f.names.end());
        if(key==VK_EXT_MEMORY_BUDGET_EXTENSION_NAME)withBudget=true;
    }
    if(ci->pNext){
        check(!f.skipControls && !f.noFeature);
        const auto* addr=static_cast<const VkPhysicalDeviceBufferDeviceAddressFeaturesKHR*>(ci->pNext);
        check(addr->bufferDeviceAddress && !addr->bufferDeviceAddressCaptureReplay);
        check(ci->enabledExtensionCount==1u+gpu::dependencyCount(f.core)+unsigned(withBudget));
        if(f.rejectRay)return VK_ERROR_FEATURE_NOT_PRESENT;
    }else check(ci->enabledExtensionCount==1u+unsigned(withBudget));
    return f.denyBudget && withBudget?VK_ERROR_EXTENSION_NOT_PRESENT:VK_SUCCESS;
}
void trial(bool request,bool stats,bool expectedRay,bool expectedBudget,unsigned attempts){
    using namespace gpu;
    for(unsigned i=0;i<dependencyCount(f.core);++i)if(!f.skipControls || i!=6)f.names.push_back(rayDependencies[i]);
    f.names.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    VkPhysicalDeviceProperties p{};p.apiVersion=VK_API_VERSION_1_2;
    VkPhysicalDeviceFeatures required{};required.robustBufferAccess=VK_TRUE;
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    const char* ext=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    info.enabledExtensionCount=1;info.ppEnabledExtensionNames=&ext;info.pEnabledFeatures=&required;
    SurfaceGpu host;VkDevice device{};
    Calls api{create,destroy,enumerate,heaps,format,instanceFn,deviceFn};
    check(host.create({}, {},p,f.core?VK_API_VERSION_1_2:VK_API_VERSION_1_1,info,device,request,stats,api)==VK_SUCCESS);
    check((host.ray()!=nullptr)==expectedRay && f.calls==attempts);
    if(expectedRay)check(host.ray()->complete() && host.ray()->scratchAlignment==256);
    auto sample=host.sample(37,true,true,1.5);
    check(sample.budgetValid==expectedBudget);
    if(expectedBudget)check(sample.deviceLocalBytes==4096 && sample.budgetBytes==2048 && sample.usageBytes==512);
    std::ostringstream report;write(report,sample);
    check(report.str().find("\"sceneGpuMs\":1.5")!=std::string::npos);
    if(!expectedBudget)check(report.str().find("\"estimatedUsageBytes\":null")!=std::string::npos);
}
#endif
}
int main()try{
    check(gpu::milliseconds(254,1,255,1000000)==3.);
    for(bool promoted:{false,true}){
        for(unsigned i=0;i<gpu::dependencyCount(promoted);++i){
            auto missing=gpu::rayDependencies[i];
            check(gpu::missingDependency(promoted,[&](std::string_view key){return key!=missing;})==missing);
        }
    }
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
    f={};trial(false,false,false,false,1);check(f.probes==0);
    f={};trial(false,true,false,true,1);
    f={};trial(true,false,true,true,1);
    f={};f.core=true;trial(true,true,true,true,1);
    f={};f.skipControls=true;trial(true,true,false,true,1);
    f={};f.noFeature=true;trial(true,true,false,true,1);
    f={};f.denyBudget=true;trial(true,true,true,false,2);
    f={};f.noDispatch=true;trial(true,true,false,true,3);check(f.destroyed==2);
    f={};f.rejectRay=true;f.denyBudget=true;trial(true,true,false,false,4);
#endif
    std::cout<<"PASS Vulkan opt-in, dependency closure, fallback, timing and memory accounting\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
