#include "render/vulkan/query_audit.h"
#include "vulkan_surface_host.h"
#include "render/actor_cost.h"
#include "render/initial_light.h"
#include "scene_sampling.h"
#include "render/vulkan/surface_gpu.h"
#include "render/vulkan/ray_scene.h"
#include "render/vulkan/directional_frame.h"
#include "render/vulkan/local_frame.h"
#include "render/vulkan/dynamic_receiver.h"
#include "presentation_pacer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::vulkan {
namespace {
std::atomic<std::uint32_t> presentedFrames{};
}
std::uint32_t PresentedFrameCount() noexcept {
    return presentedFrames.load(std::memory_order_relaxed);
}
#if defined(__ANDROID__) || defined(PAL4_IOS)
std::uint32_t AndroidPresentedFrameCount() noexcept {return PresentedFrameCount();}
#endif
namespace {
using Light=portable::DirectionalLight;
#ifdef PAL4_VULKAN_DIRECTIONAL
Light SelectLight(Light configured){
    if(!configured.valid())return {};
#ifdef _MSC_VER
    std::size_t length{};char mode[16]{};
    if(getenv_s(&length,mode,sizeof mode,"PAL4_VK_SUN")!=0)return configured;
#else
    const char* mode=std::getenv("PAL4_VK_SUN");
    if(!mode)mode="";
#endif
    if(!std::strcmp(mode,"ray"))configured.mode=Light::Mode::query;
    else if(!std::strcmp(mode,"raster"))configured.mode=Light::Mode::raster;
    else if(!std::strcmp(mode,"off"))configured.mode=Light::Mode::off;
    configured.audit=configured.audit || gpu::enabled("PAL4_VK_SUN_AUDIT");
    if(gpu::enabled("PAL4_VK_DYNAMIC_CASTERS"))configured.dynamicTriangles=32768;
    if(gpu::enabled("PAL4_VK_BOUNCE")){configured.reflection=.28f;configured.indirect=.42f;}
    return configured;
}
#endif
bool MeasureGpu(){
#ifdef _MSC_VER
    std::size_t length{};
    char value[8]{};
    return getenv_s(&length,value,sizeof(value),"PAL4_VK_GPU_TIMING")==0 && !std::strcmp(value,"1");
#else
    const auto* value=std::getenv("PAL4_VK_GPU_TIMING");
    return value && !std::strcmp(value,"1");
#endif
}
void Check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(what) + ": VkResult " + std::to_string(result));
}
// The player uses rasterization and compute. Optional GPU experiments must
// not restrict device selection or enable unused features on the game device.
constexpr std::array<const char*, 1> deviceExtensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
bool SupportsExtensions(VkPhysicalDevice gpu, std::span<const char* const> required) {
    std::uint32_t count{};
    if (vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr) != VK_SUCCESS) return false;
    std::vector<VkExtensionProperties> available(count);
    if (vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, available.data()) != VK_SUCCESS) return false;
    return std::all_of(required.begin(), required.end(), [&](const char* name) {
        return std::any_of(available.begin(), available.end(), [&](const auto& e) { return std::strcmp(name, e.extensionName) == 0; });
    });
}
}

struct SurfaceHost::Impl {
    DrawableExtent drawableExtent;
    CreateSurface createSurface;
    HostPolicy policy{};
    portable::DirectionalLight directional{};
    float sceneAnisotropy{1.f};
    PresentationPacer pacer;
    VkInstance instance{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    // [PAL4_OHOS 启用] 持久化管线缓存：仅当 HostPolicy::pipelineCachePath 非空时创建。
    // 缓存头部携带 vendor/device/pipelineCacheUUID，加载前校验以兼容驱动升级与换机。
    VkPipelineCache pipelineCache{};
    VkQueue queue{};
    std::uint32_t family{};
    VkSwapchainKHR swapchain{};
    VkFormat format{};
    VkPresentModeKHR presentMode=VK_PRESENT_MODE_FIFO_KHR;
    VkExtent2D extent{},createdDrawable{};
    bool writableMainImage{};
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkSemaphore> finished;
    std::function<void()> retireSwapchainAttachments;
    VkCommandPool pool{};
    struct Submission {
        VkCommandBuffer command{};
        VkSemaphore acquired{};
        VkFence fence{};
        bool presented{};
        std::uint64_t recorded{};
        RayFrame ray;
        DirectionalFrame sun;
        DirectionalFrame point;
    };
    // A simulation step commonly renders two shadow cameras before the
    // swapchain. Keep their command resources independent of the prior scene.
    std::array<Submission,4> slots{};
    std::uint32_t slot{},nextSlot{};
    Submission* lastScene{};
    VkQueryPool timestamps{};
    std::uint64_t timestampMask{},submitted{},measured{};
    double timestampPeriod{};
    GpuTiming timing{};
    gpu::SurfaceGpu optionalGpu;
    bool counters{},geometryProbe{};
    std::uint64_t displaySubmissions{};
    SurfaceGpuSample Sample()const noexcept {
        return optionalGpu.sample(measured,timing.supported,timing.sceneValid,timing.sceneMs);
    }
    // One pair per submission slot. Offscreen passes must not impersonate
    // the end of a displayed frame, or clobber its sample before collection.
    void CollectTiming(Submission& item) noexcept{
        if(!item.recorded)return;
        if(item.recorded>measured){
            std::uint64_t ticks[2]{};
            const auto first=static_cast<std::uint32_t>(&item-slots.data())*2u;
            const auto result=vkGetQueryPoolResults(device,timestamps,first,2,sizeof(ticks),ticks,
                                                   sizeof(ticks[0]),VK_QUERY_RESULT_64_BIT);
            timing.sceneValid=result==VK_SUCCESS;
            timing.sceneMs=timing.sceneValid?gpu::milliseconds(ticks[0],ticks[1],timestampMask,timestampPeriod):0.;
            measured=item.recorded;
        }
        item.recorded=0;
    }
    std::uint32_t SlotCount()const noexcept{return policy.pipelineSceneSubmissions?4u:1u;}
    Submission& Current()noexcept{return slots[slot];}
    void BeginSlot(bool scene){
        slot=nextSlot;
        auto& current=Current();
        Check(vkWaitForFences(device,1,&current.fence,VK_TRUE,UINT64_MAX),"wait submission slot");
        CollectTiming(current);
        current.sun.retire();current.point.retire();
        if(optionalGpu.ray())current.ray.retire();
        current.presented=false;
        if(scene){
            // Bound input latency and retire the older scene capture before
            // the renderer can recycle it. Never rely on presentation order
            // to recycle acquire semaphores.
            for(auto& older:slots)if(older.presented && &older!=lastScene){
                Check(vkWaitForFences(device,1,&older.fence,VK_TRUE,UINT64_MAX),"wait older scene");
                CollectTiming(older);
                older.sun.retire();older.point.retire();
                if(optionalGpu.ray())older.ray.retire();
                older.presented=false;
            }
        }
    }
    void Started()noexcept{nextSlot=(slot+1)%SlotCount();}
    std::uint32_t imageIndex{};
    bool frame{}, offscreen{}, needsResize{}, uncappedPresentation{}, compositorRotating{};

    // [PAL4_OHOS 启用] 把已编译的 GPU 管线机器码写回应用沙箱，供下次启动复用。
    void SavePipelineCache() noexcept {
        if (!device || !pipelineCache || policy.pipelineCachePath.empty()) return;
        std::size_t size = 0;
        if (vkGetPipelineCacheData(device, pipelineCache, &size, nullptr) != VK_SUCCESS || !size) return;
        std::vector<std::uint8_t> bytes(size);
        if (vkGetPipelineCacheData(device, pipelineCache, &size, bytes.data()) != VK_SUCCESS) return;
        bytes.resize(size);
        std::error_code ec;
        std::filesystem::create_directories(policy.pipelineCachePath.parent_path(), ec);
        std::ofstream out(policy.pipelineCachePath, std::ios::binary | std::ios::trunc);
        if (out) out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    ~Impl() {
        if (device) vkDeviceWaitIdle(device);
        SavePipelineCache();
        if (device && pipelineCache) vkDestroyPipelineCache(device, pipelineCache, nullptr);
        DestroySwapchain();
        for(auto& item:slots){
            item.sun.retire();item.point.retire();
            item.ray.retire();
            if(device && item.fence)vkDestroyFence(device,item.fence,nullptr);
            if(device && item.acquired)vkDestroySemaphore(device,item.acquired,nullptr);
        }
        if (device && pool) vkDestroyCommandPool(device, pool, nullptr);
        if (device && timestamps) vkDestroyQueryPool(device,timestamps,nullptr);
        if (device) vkDestroyDevice(device, nullptr);
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }
    void DestroySwapchain() noexcept {
        if (swapchain && retireSwapchainAttachments) retireSwapchainAttachments();
        for (auto semaphore : finished) vkDestroySemaphore(device, semaphore, nullptr);
        finished.clear();
        for (auto view : views) vkDestroyImageView(device, view, nullptr);
        views.clear(); images.clear();
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }
    void RetireSurface() noexcept {
        DestroySwapchain();
        vkDestroySurfaceKHR(instance,surface,nullptr);
        surface=VK_NULL_HANDLE;
    }
    // Called only at swapchain creation (initially or after device idle).
    // The UI thread may retire the window between any two WSI queries.
    bool SurfaceQuery(VkResult result, const char* operation) {
        if (policy.recoverSurfaceLoss && result==VK_ERROR_OUT_OF_DATE_KHR) {
            needsResize=true;
            return false;
        }
        if (policy.recoverSurfaceLoss && result==VK_ERROR_SURFACE_LOST_KHR) {
            RetireSurface();
            return false;
        }
        Check(result,operation);
        return true;
    }
    bool CreateSwapchain() {
        if (!surface) return false;
        const auto drawable=drawableExtent();
        if (!drawable.width || !drawable.height) return false;
        VkSurfaceCapabilitiesKHR caps{};
        if (!SurfaceQuery(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "surface capabilities")) return false;
        const auto size=SwapchainSize(caps,drawable,policy.followDrawableSize,policy.renderScalePercent);
        if (!size.width || !size.height) return false;
        std::uint32_t count{};
        if (!SurfaceQuery(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr), "surface format count")) return false;
        if (!count) throw std::runtime_error("Vulkan surface has no formats");
        std::vector<VkSurfaceFormatKHR> formats(count);
        if (!SurfaceQuery(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data()), "surface formats")) return false;
        auto chosen = formats.front();
        for (const auto& value : formats) if (value.format == VK_FORMAT_B8G8R8A8_UNORM && value.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = value; break; }
        auto imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount) imageCount = std::min(imageCount, caps.maxImageCount);
        VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if (!(caps.supportedCompositeAlpha & alpha)) {
            for (auto candidate : {VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
                if (caps.supportedCompositeAlpha & candidate) { alpha = candidate; break; }
        }
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface=surface; info.minImageCount=imageCount; info.imageFormat=chosen.format; info.imageColorSpace=chosen.colorSpace;
        if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
            throw std::runtime_error("Vulkan surface does not support frame readback");
        info.imageExtent=size; info.imageArrayLayers=1; info.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
#ifdef PAL4_TEST_GPU_SCENE_CAPTURE
        if(!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
            throw std::runtime_error("GPU scene capture test requires a transfer destination");
#endif
        info.imageUsage|=caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform=caps.currentTransform;
        // The scene and UI use window coordinates. Identity lets the compositor orient the frame.
        if (policy.compositorHandlesOrientation && (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR))
            info.preTransform=VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        info.compositeAlpha=alpha;
        info.presentMode=VK_PRESENT_MODE_FIFO_KHR;
        if(uncappedPresentation){
            if (!SurfaceQuery(vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&count,nullptr),"surface present mode count")) return false;
            std::vector<VkPresentModeKHR> modes(count);
            if (!SurfaceQuery(vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&count,modes.data()),"surface present modes")) return false;
            modes.resize(count);
            for(const auto mode:{VK_PRESENT_MODE_IMMEDIATE_KHR,VK_PRESENT_MODE_MAILBOX_KHR}){
                if(std::find(modes.begin(),modes.end(),mode)!=modes.end()){info.presentMode=mode;break;}
            }
        }
        info.clipped=VK_TRUE; info.oldSwapchain=swapchain;
        VkSwapchainKHR next{};
        if (!SurfaceQuery(vkCreateSwapchainKHR(device, &info, nullptr, &next), "create swapchain")) {
            // Passing oldSwapchain retires it even if creation fails.
            DestroySwapchain();
            return false;
        }
        // Swapchain creation succeeded: old resources may now retire.
        DestroySwapchain(); swapchain=next; format=chosen.format; extent=size;presentMode=info.presentMode;
        compositorRotating=info.preTransform!=caps.currentTransform;
        Check(vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr), "swapchain image count");
        images.resize(count);
        Check(vkGetSwapchainImagesKHR(device, swapchain, &count, images.data()), "swapchain images");
        views.reserve(images.size());
        finished.reserve(images.size());
        const VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (auto image : images) {
            VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image=image; view.viewType=VK_IMAGE_VIEW_TYPE_2D; view.format=format;
            view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkImageView handle{};
            Check(vkCreateImageView(device, &view, nullptr, &handle), "create swapchain image view");
            views.push_back(handle);
            VkSemaphore semaphore{};
            Check(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &semaphore), "create image presentation semaphore");
            finished.push_back(semaphore);
        }
        writableMainImage=(info.imageUsage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)!=0;
        createdDrawable=drawable;
        needsResize=false;
        return true;
    }
};

SurfaceHost::SurfaceHost(std::span<const char* const> instanceExtensions, CreateSurface createSurface, DrawableExtent drawableExtent, HostPolicy policy)
    : impl_(std::make_unique<Impl>()) {
    if (!createSurface || !drawableExtent || instanceExtensions.empty()) throw std::invalid_argument("Vulkan host surface callbacks are required");
    auto& s=*impl_; s.drawableExtent=std::move(drawableExtent);s.policy=policy;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.pApplicationName="PAL4";
    app.apiVersion=policy.apiVersion;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; instanceInfo.pApplicationInfo=&app;
    instanceInfo.enabledExtensionCount=static_cast<std::uint32_t>(instanceExtensions.size()); instanceInfo.ppEnabledExtensionNames=instanceExtensions.data();
    Check(vkCreateInstance(&instanceInfo, nullptr, &s.instance), "create instance");
    s.surface=createSurface(s.instance);
    if (!s.surface) throw std::runtime_error("surface factory returned a null Vulkan surface");
    s.createSurface=std::move(createSurface);
    std::uint32_t count{}; Check(vkEnumeratePhysicalDevices(s.instance, &count, nullptr), "physical device count");
    std::vector<VkPhysicalDevice> devices(count); Check(vkEnumeratePhysicalDevices(s.instance, &count, devices.data()), "physical devices");
    for (auto gpu : devices) {
        VkPhysicalDeviceProperties properties{}; vkGetPhysicalDeviceProperties(gpu, &properties);
        if(properties.apiVersion<policy.apiVersion || !SupportsExtensions(gpu,deviceExtensions))continue;
        std::uint32_t n{}; vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> queues(n); vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, queues.data());
        for (std::uint32_t i=0; i<n; ++i) {
            VkBool32 present{}; Check(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, s.surface, &present), "surface support");
            if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (queues[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && present) {
                s.physical=gpu; s.family=i;
                const auto bits=queues[i].timestampValidBits;
                if(bits>0 && bits<=64)s.timestampMask=UINT64_MAX>>(64u-bits);
                break;
            }
        }
        if (s.physical) break;
    }
    if (!s.physical) throw std::runtime_error("No compatible Vulkan GPU supports the required graphics and presentation capabilities");
    const float priority=1.0f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; queueInfo.queueFamilyIndex=s.family; queueInfo.queueCount=1; queueInfo.pQueuePriorities=&priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; deviceInfo.queueCreateInfoCount=1; deviceInfo.pQueueCreateInfos=&queueInfo;
    deviceInfo.enabledExtensionCount=static_cast<std::uint32_t>(deviceExtensions.size()); deviceInfo.ppEnabledExtensionNames=deviceExtensions.data();
    s.pacer=PresentationPacer(policy.frameRateLimit);
    VkPhysicalDeviceProperties selected{};
    vkGetPhysicalDeviceProperties(s.physical,&selected);
    VkPhysicalDeviceFeatures features{};
    const bool robust=NeedsRobustBufferAccess(selected.vendorID,selected.deviceName);
    if(robust || policy.sceneAnisotropy>1){
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(s.physical,&supported);
        if(robust)features.robustBufferAccess=supported.robustBufferAccess;
        s.sceneAnisotropy=ResolveSceneAnisotropy(policy.sceneAnisotropy,supported.samplerAnisotropy,
                                                 selected.limits.maxSamplerAnisotropy);
        features.samplerAnisotropy=s.sceneAnisotropy>1.f;
        deviceInfo.pEnabledFeatures=&features;
    }
#ifdef __APPLE__
    // VK_KHR_portability_subset must be enabled when advertised by the device.
    constexpr std::array appleExtensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME, "VK_KHR_portability_subset"};
    if (SupportsExtensions(s.physical, appleExtensions)) {
        deviceInfo.enabledExtensionCount = static_cast<std::uint32_t>(appleExtensions.size());
        deviceInfo.ppEnabledExtensionNames = appleExtensions.data();
    }
#endif
    s.geometryProbe=gpu::enabled("PAL4_VK_RAY_QUERY");
#ifdef PAL4_VULKAN_DIRECTIONAL
    s.directional=SelectLight(portable::InitialLight::Current()?*portable::InitialLight::Current():Light{});
#else
    s.directional={};
#endif
    const auto& sun=s.directional;
    const auto* baseFeatures=deviceInfo.pEnabledFeatures;
    auto audited=features;
    const auto* lamps=local::requested();
    if((sun.enabled() && sun.audit)||(lamps&&lamps->device.audit)){
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(s.physical,&supported);
        if(supported.fragmentStoresAndAtomics){
            audited.fragmentStoresAndAtomics=VK_TRUE;
            deviceInfo.pEnabledFeatures=&audited;s.counters=true;
        }
    }
    auto create=[&]{
        return s.optionalGpu.create(s.instance,s.physical,selected,policy.apiVersion,deviceInfo,s.device,
            s.geometryProbe || (sun.enabled() && sun.mode==Light::Mode::query) || portable::points::wantsQuery(lamps),
            sun.enabled() || lamps || gpu::enabled("PAL4_VK_GPU_STATS"));
    };
    auto status=create();
    if(status!=VK_SUCCESS && s.counters){
        deviceInfo.pEnabledFeatures=baseFeatures;s.counters=false;
        s.optionalGpu={};s.device=VK_NULL_HANDLE;status=create();
    }
    Check(status,"create logical device");
    vkGetDeviceQueue(s.device, s.family, 0, &s.queue);
    if((s.optionalGpu.diagnostics || MeasureGpu()) && s.timestampMask && selected.limits.timestampPeriod>0){
        VkQueryPoolCreateInfo queries{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        queries.queryType=VK_QUERY_TYPE_TIMESTAMP;
        queries.queryCount=2u*s.SlotCount();
        VkQueryPool pool{};
        if(vkCreateQueryPool(s.device,&queries,nullptr,&pool)==VK_SUCCESS){
            s.timestamps=pool;
            s.timestampPeriod=selected.limits.timestampPeriod;
            s.timing.supported=true;
        }
    }
    // [PAL4_OHOS 启用] 加载上次持久化的 VkPipelineCache，避免 SPIR-V 每次启动重编。
    // 其他平台未设置 pipelineCachePath，故不创建缓存，行为与上游一致。
    if (!policy.pipelineCachePath.empty()) {
        std::vector<std::uint8_t> initialData;
        std::ifstream in(policy.pipelineCachePath, std::ios::binary);
        if (in) {
            std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (bytes.size() >= sizeof(VkPipelineCacheHeaderVersionOne)) {
                VkPipelineCacheHeaderVersionOne header{};
                std::memcpy(&header, bytes.data(), sizeof(header));
                if (header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
                    header.vendorID == selected.vendorID && header.deviceID == selected.deviceID &&
                    std::memcmp(header.pipelineCacheUUID, selected.pipelineCacheUUID, VK_UUID_SIZE) == 0)
                    initialData = std::move(bytes);
            }
        }
        VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        cacheInfo.initialDataSize = initialData.size();
        cacheInfo.pInitialData = initialData.data();
        VkResult cacheResult = vkCreatePipelineCache(s.device, &cacheInfo, nullptr, &s.pipelineCache);
        if (cacheResult != VK_SUCCESS && !initialData.empty()) {
            // 缓存文件损坏或已被驱动拒绝时，以空缓存重试并覆盖旧文件。
            cacheInfo.initialDataSize = 0;
            cacheInfo.pInitialData = nullptr;
            Check(vkCreatePipelineCache(s.device, &cacheInfo, nullptr, &s.pipelineCache), "create pipeline cache");
        } else {
            Check(cacheResult, "create pipeline cache");
        }
    }
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; poolInfo.queueFamilyIndex=s.family;
    Check(vkCreateCommandPool(s.device, &poolInfo, nullptr, &s.pool), "create command pool");
    VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; allocation.commandPool=s.pool; allocation.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; allocation.commandBufferCount=1;
    VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fenceInfo.flags=VK_FENCE_CREATE_SIGNALED_BIT;
    for(unsigned i=0;i<s.SlotCount();++i){
        auto& item=s.slots[i];
        Check(vkAllocateCommandBuffers(s.device,&allocation,&item.command),"allocate command buffer");
        Check(vkCreateSemaphore(s.device,&semaphore,nullptr,&item.acquired),"create acquire semaphore");
        Check(vkCreateFence(s.device,&fenceInfo,nullptr,&item.fence),"create frame fence");
    }
    s.CreateSwapchain();
    if(s.optionalGpu.diagnostics)gpu::trace(s.Sample());
}
SurfaceHost::~SurfaceHost(){receivers::current.clear(this);local::clear(*this);}
bool SurfaceHost::BeginFrame() {
    auto& s=*impl_; if (s.frame) throw std::logic_error("frame already active");
    const auto drawable=s.drawableExtent();
    if (!s.surface || !drawable.width || !drawable.height) return false;
    // Preview sampled before BeginFrame. Consume once, even if acquire fails.
    const auto requestedAudit=std::exchange(auditRequest,AuditFrameKey{});
    auditFrameKey={};queryaudit::capture.reset();
    auto& span=actorcost::present;
    span.start();
    actorcost::Timer slotTime(span.enabled,span.slotNs);
    s.BeginSlot(true);
    slotTime.stop();
    // Compare against the requested size, not the clamped result: a device
    // limit or continuous SUBOPTIMAL rotation must not stall every frame.
    if(s.policy.followDrawableSize && DrawableChanged(s.createdDrawable,drawable))s.needsResize=true;
    if (!s.swapchain || s.needsResize) { Check(vkDeviceWaitIdle(s.device), "wait before resize"); if (!s.CreateSwapchain()) return false; }
    actorcost::Timer acquireTime(span.enabled,span.acquireNs);
    auto result=vkAcquireNextImageKHR(s.device, s.swapchain, UINT64_MAX, s.Current().acquired, VK_NULL_HANDLE, &s.imageIndex);
    if (result==VK_ERROR_OUT_OF_DATE_KHR) {
        s.needsResize=true;
        // A resize can arrive between the caller's readiness check and image
        // acquisition. Retry once with the current nonempty surface.
        Check(vkDeviceWaitIdle(s.device), "wait before resize");
        if (!s.CreateSwapchain()) return false;
        result=vkAcquireNextImageKHR(s.device, s.swapchain, UINT64_MAX, s.Current().acquired, VK_NULL_HANDLE, &s.imageIndex);
        if (result==VK_ERROR_OUT_OF_DATE_KHR) { s.needsResize=true; return false; }
    }
    if (s.policy.recoverSurfaceLoss && result==VK_ERROR_SURFACE_LOST_KHR) {
        SetSurfaceAvailable(false);
        return false;
    }
    acquireTime.stop();
    if (result!=VK_SUCCESS && result!=VK_SUBOPTIMAL_KHR) Check(result, "acquire image");
    s.needsResize=NeedsSurfaceResize(result,s.compositorRotating);
    Check(vkResetCommandBuffer(s.Current().command, 0), "reset command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(s.Current().command, &begin), "begin command buffer");
    if(s.timestamps){
        vkCmdResetQueryPool(s.Current().command,s.timestamps,s.slot*2u,2);
        vkCmdWriteTimestamp(s.Current().command,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,s.timestamps,s.slot*2u);
    }
    s.Current().sun.light=s.directional;
    local::prepare(*this,s.Current().point);
    auditFrameKey=requestedAudit;
    if(auditFrameKey.frame && directionalCounters()){
        auto wants=[](const DirectionalFrame& f){
            return f.light.audit && f.light.mode==portable::DirectionalLight::Mode::query;
        };
        const auto* lamps=local::get(*this);
        queryaudit::begin(wants(s.Current().sun) || (lamps && wants(*lamps)));
    }
    receivers::current.start(this,s.Current().sun,local::get(*this));
    s.Started();s.frame=true;s.offscreen=false; return true;
}
void SurfaceHost::SubmitAndPresent() {
    auto& s=*impl_; if (!s.frame || s.offscreen) throw std::logic_error("no active swapchain frame");
    if(s.Current().sun.writes||s.Current().point.writes){
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(s.Current().command,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
    }
    if(s.timestamps)vkCmdWriteTimestamp(s.Current().command,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,s.timestamps,s.slot*2u+1u);
    Check(vkEndCommandBuffer(s.Current().command), "end command buffer");
    Check(vkResetFences(s.device, 1, &s.Current().fence), "reset frame fence");
    const VkPipelineStageFlags waitStage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO}; submit.waitSemaphoreCount=1; submit.pWaitSemaphores=&s.Current().acquired; submit.pWaitDstStageMask=&waitStage;
    // Acquiring this image again also retires the present operation that
    // waited on its semaphore. The render fence alone cannot prove that.
    const auto finished=s.finished.at(s.imageIndex);
    submit.commandBufferCount=1; submit.pCommandBuffers=&s.Current().command; submit.signalSemaphoreCount=1; submit.pSignalSemaphores=&finished;
    // The build precedes the frame on this queue and shares its retirement fence.
    // Do not mark the BLAS reusable until the submit has actually succeeded.
    auto* ray=rayFrame();
    VkCommandBuffer commands[3];
    if(ray){
        std::uint32_t used=0;
        if(auto world=ray->prelude())commands[used++]=world;
        if(auto actors=ray->motionPrelude()){
            auto& sun=s.Current().sun;
            if(sun.report && sun.writes)sun.report->actorPrefix(ray->actorPrefix());
            commands[used++]=actors;
        }
        commands[used++]=s.Current().command;
        submit.commandBufferCount=used;submit.pCommandBuffers=commands;
    }
    if(auditFrameKey.frame){
        queryaudit::publish(s.Current().sun);
        queryaudit::publish(s.Current().point);
        queryaudit::capture.reset();auditFrameKey={};
    }
    if(receivers::current.host==this){
        receivers::current.sun.commit(s.Current().sun);
        receivers::current.points.commit(s.Current().point);
        receivers::current.clear(this);
    }
    auto& span=actorcost::present;
    actorcost::Timer submitTime(span.enabled,span.submitNs);
    Check(vkQueueSubmit(s.queue, 1, &submit, s.Current().fence), "submit frame"); s.frame=false;
    submitTime.stop();
    if(ray)ray->accepted();
    s.Current().sun.submitted=true;
    s.Current().point.submitted=true;local::clear(*this);
    if(s.timestamps)s.Current().recorded=++s.submitted;
    s.Current().presented=true;s.lastScene=&s.Current();
    if(s.optionalGpu.diagnostics){
        ++s.displaySubmissions;
        if(s.displaySubmissions==3 || s.displaySubmissions%120==0)gpu::trace(s.Sample());
    }
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; present.waitSemaphoreCount=1; present.pWaitSemaphores=&finished;
    present.swapchainCount=1; present.pSwapchains=&s.swapchain; present.pImageIndices=&s.imageIndex;
    actorcost::Timer pacingTime(span.enabled,span.pacingNs);
    s.pacer.Wait();
    pacingTime.stop();
    actorcost::Timer presentTime(span.enabled,span.presentNs);
    const auto result=vkQueuePresentKHR(s.queue, &present);
    presentTime.stop();
    span.report(s.measured,s.timing.supported && s.timing.sceneValid,s.timing.sceneMs);
    if (result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR)
        presentedFrames.fetch_add(1, std::memory_order_relaxed);
    // The compositor can retire the native window before SDL delivers the
    // background event. The next foreground event binds the new window.
    if(s.policy.recoverSurfaceLoss && result==VK_ERROR_SURFACE_LOST_KHR){SetSurfaceAvailable(false);return;}
    if (NeedsSurfaceResize(result,s.compositorRotating)) s.needsResize=true;
    else if (result!=VK_SUBOPTIMAL_KHR) Check(result, "present frame");
}
void SurfaceHost::DiscardFrame() {
    auto& s=*impl_;
    if (!s.frame) throw std::logic_error("no frame to discard");
    queryaudit::capture.reset();auditFrameKey={};
    // The command buffer has never been submitted. Reset it before the device
    // destroys framebuffer resources referenced by its recorded commands.
    Check(vkResetCommandBuffer(s.Current().command, 0), "reset discarded command buffer");
    s.Current().sun.retire();
    s.Current().point.retire();
    if(auto* ray=rayFrame())ray->retire();
    receivers::current.clear(this);

    local::clear(*this);
    if (!s.offscreen) {
        // Consume the acquire semaphore without submitting the discarded work.
        // Wait for that submission before reusing the semaphore/fence. The
        // acquired image remains with the old swapchain, which is retired on
        // the next BeginFrame; no partial image reaches presentation.
        Check(vkResetFences(s.device, 1, &s.Current().fence), "reset discard fence");
        const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount=1;submit.pWaitSemaphores=&s.Current().acquired;
        submit.pWaitDstStageMask=&stage;
        Check(vkQueueSubmit(s.queue,1,&submit,s.Current().fence), "consume discard acquire semaphore");
        Check(vkWaitForFences(s.device,1,&s.Current().fence,VK_TRUE,UINT64_MAX), "wait discard fence");
        s.needsResize=true;
    }
    s.frame=false;s.offscreen=false;
}
void SurfaceHost::BeginOffscreen() {
    auto& s=*impl_;if(s.frame)throw std::logic_error("frame already active");
    s.BeginSlot(false);
    Check(vkResetCommandBuffer(s.Current().command,0),"reset offscreen command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(s.Current().command,&begin),"begin offscreen command buffer");s.Started();s.frame=true;s.offscreen=true;
}
void SurfaceHost::SubmitOffscreen() {
    auto& s=*impl_;if(!s.frame||!s.offscreen)throw std::logic_error("no active offscreen frame");
    Check(vkEndCommandBuffer(s.Current().command),"end offscreen command buffer");Check(vkResetFences(s.device,1,&s.Current().fence),"reset offscreen fence");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&s.Current().command;
    Check(vkQueueSubmit(s.queue,1,&submit,s.Current().fence),"submit offscreen frame");s.frame=false;s.offscreen=false;
}
void SurfaceHost::Resize() { if (impl_->frame) throw std::logic_error("resize during frame"); impl_->needsResize=true; }
void SurfaceHost::SetSurfaceAvailable(bool available) {
    auto& s=*impl_;
    if(available==bool(s.surface))return;
    if(s.frame)throw std::logic_error("surface change during frame");
    if(available){
        s.surface=s.createSurface(s.instance);
        // A queued resume can outlive its native window. Stay suspended until
        // the next restore/resume; initial construction still requires a surface.
        if (!s.surface && s.policy.recoverSurfaceLoss) return;
        if(!s.surface)throw std::runtime_error("surface factory returned a null Vulkan surface");
        s.needsResize=true;
    }else{
        WaitIdle();
        s.RetireSurface();
    }
}
bool SurfaceHost::HasSurface() const noexcept { return bool(impl_->surface); }
bool SurfaceHost::ReadyToPresent() const noexcept {
    const auto& s=*impl_;
    if (!s.surface) return false;
    const auto drawable=s.drawableExtent();
    if (!drawable.width || !drawable.height) return false;
    if (s.swapchain && !s.needsResize) return true;

    VkSurfaceCapabilitiesKHR caps{};
    const auto result=vkGetPhysicalDeviceSurfaceCapabilitiesKHR(s.physical,s.surface,&caps);
    // Leave unexpected VkResults to the normal begin path, which reports them.
    return result!=VK_SUCCESS || (caps.currentExtent.width && caps.currentExtent.height &&
           caps.maxImageExtent.width && caps.maxImageExtent.height);
}
void SurfaceHost::SetUncappedPresentation(bool enabled) {
    if(impl_->uncappedPresentation==enabled)return;
    Resize();
    impl_->uncappedPresentation=enabled;
}
VkPresentModeKHR SurfaceHost::presentationMode() const noexcept {return impl_->presentMode;}
float SurfaceHost::sceneAnisotropy() const noexcept {return impl_->sceneAnisotropy;}
bool SurfaceHost::SetDirectionalLight(const portable::DirectionalLight& input)noexcept{
#ifdef PAL4_VULKAN_DIRECTIONAL
    if(!input.valid())return false;
    impl_->directional=input;return true;
#else
    (void)input;return false;
#endif
}
bool SurfaceHost::directionalCounters()const noexcept{return impl_->counters;}
bool SurfaceHost::wantsBounce()const noexcept{
    return impl_->directional.bounceEnabled() && impl_->directional.mode==Light::Mode::query;
}
DirectionalFrame* SurfaceHost::directionalFrame()noexcept{
    auto& s=*impl_;
    return s.frame && !s.offscreen && s.Current().sun.light.enabled()?&s.Current().sun:nullptr;
}
RayFrame* SurfaceHost::rayFrame() noexcept {
    auto& s=*impl_;
    if(!s.optionalGpu.ray() || !s.frame || s.offscreen)return nullptr;
    const auto& light=s.Current().sun.light;
    return s.geometryProbe || local::query(*this) || (light.enabled() && light.mode==Light::Mode::query)?&s.Current().ray:nullptr;
}
const RayQueryDevice* SurfaceHost::rayQueryDevice() const noexcept {
    return impl_->optionalGpu.ray();
}
Host::ResourceLimitsWriter SurfaceHost::CreateResourceLimitsWriter() const {
    if(!impl_->optionalGpu.diagnostics)return {};
    return [this](std::ostream& out){
        (void)LastGpuTiming();
        gpu::write(out,impl_->Sample());
    };
}
Host::GpuTiming SurfaceHost::LastGpuTiming() const noexcept {
    auto& s=*impl_;
    if(s.lastScene && s.lastScene->recorded && vkGetFenceStatus(s.device,s.lastScene->fence)==VK_SUCCESS)
        s.CollectTiming(*s.lastScene);
    return s.timing;
}
void SurfaceHost::WaitIdle() {
    auto& s=*impl_;
    Check(vkDeviceWaitIdle(s.device), "wait device idle");
    for(auto& item:s.slots)if(!s.frame || &item!=&s.Current()){
        item.sun.retire();item.point.retire();item.ray.retire();
    }
}
void SurfaceHost::WaitFrameSubmission() {
    const auto& s=*impl_;
    for(unsigned i=0;i<s.SlotCount();++i)
        Check(vkWaitForFences(s.device,1,&s.slots[i].fence,VK_TRUE,UINT64_MAX),"wait shared frame fence");
}
std::uint32_t SurfaceHost::frameSlotCount()const noexcept{return impl_->SlotCount();}
std::uint32_t SurfaceHost::frameSlot()const noexcept{return impl_->slot;}
void SurfaceHost::BindSwapchainRetirement(std::function<void()> callback) {
    if (!callback || impl_->frame || impl_->retireSwapchainAttachments)
        throw std::logic_error("swapchain attachment retirement already bound or unavailable");
    impl_->retireSwapchainAttachments=std::move(callback);
}
void SurfaceHost::UnbindSwapchainRetirement() noexcept { impl_->retireSwapchainAttachments={}; }
VkPipelineCache SurfaceHost::pipelineCache() const noexcept { return impl_->pipelineCache; }
void SurfaceHost::FlushPipelineCache() { impl_->SavePipelineCache(); }
VkDevice SurfaceHost::device() const noexcept { return impl_->device; }
VkPhysicalDevice SurfaceHost::physicalDevice() const noexcept { return impl_->physical; }
VkQueue SurfaceHost::queue() const noexcept { return impl_->queue; }
std::uint32_t SurfaceHost::queueFamily() const noexcept { return impl_->family; }
VkCommandBuffer SurfaceHost::commandBuffer() const noexcept { return impl_->frame ? impl_->Current().command : VK_NULL_HANDLE; }
VkImage SurfaceHost::currentImage() const noexcept { return impl_->frame && !impl_->offscreen ? impl_->images[impl_->imageIndex] : VK_NULL_HANDLE; }
VkImageView SurfaceHost::currentImageView() const noexcept { return impl_->frame && !impl_->offscreen ? impl_->views[impl_->imageIndex] : VK_NULL_HANDLE; }
VkFormat SurfaceHost::format() const noexcept { return impl_->format; }
bool SurfaceHost::canWriteMainImage() const noexcept { return impl_->writableMainImage; }
VkExtent2D SurfaceHost::extent() const noexcept { return impl_->extent; }
}
