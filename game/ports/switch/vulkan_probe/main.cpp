#include <switch.h>
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_VI_NN
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <stdexcept>
#include <vector>
#include "offscreen_draw.h"
#include "atomic_basic_vert.h"
#include "atomic_basic_frag.h"

extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance, const char*);

namespace {
FILE* log_file{};
void Report(const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    std::vprintf(format, args);
    va_end(args);
    if (log_file) {
        std::vfprintf(log_file, format, copy);
        std::fflush(log_file);
    }
    va_end(copy);
}

template<class T> T Require(T function, const char* name) {
    if (!function) throw std::runtime_error(name);
    return function;
}

void Check(VkResult result, const char* stage) {
    Report("%s: %d\n", stage, static_cast<int>(result));
    if (result != VK_SUCCESS) throw std::runtime_error(stage);
}

void PresentFrame(VkInstance instance, VkPhysicalDevice gpu, VkDevice device,
                  PFN_vkGetDeviceProcAddr deviceProc, VkQueue queue, uint32_t family,
                  VkCommandPool pool, VkImage rendered, uint32_t rasterSize) {
#define INSTANCE(name) Require(reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name)), #name)
#define DEVICE(name) Require(reinterpret_cast<PFN_##name>(deviceProc(device, #name)), #name)
    VkSurfaceKHR surface{};
    VkSwapchainKHR swapchain{};
    VkFence acquired{};
    const auto cleanup = [&] {
        if (swapchain) DEVICE(vkDeviceWaitIdle)(device);
        if (acquired) DEVICE(vkDestroyFence)(device, acquired, nullptr);
        if (swapchain) DEVICE(vkDestroySwapchainKHR)(device, swapchain, nullptr);
        if (surface) INSTANCE(vkDestroySurfaceKHR)(instance, surface, nullptr);
    };
    try {
        VkViSurfaceCreateInfoNN native{VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN};
        native.window = nwindowGetDefault();
        if (!native.window) throw std::runtime_error("No libnx native window");
        Check(INSTANCE(vkCreateViSurfaceNN)(instance, &native, nullptr, &surface), "Create Switch VI surface");
        VkBool32 supported{};
        Check(INSTANCE(vkGetPhysicalDeviceSurfaceSupportKHR)(gpu, family, surface, &supported), "Query present queue");
        if (!supported) throw std::runtime_error("Graphics queue cannot present");
        VkSurfaceCapabilitiesKHR caps{};
        Check(INSTANCE(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)(gpu, surface, &caps), "Read surface capabilities");
        if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
            throw std::runtime_error("Swapchain does not support transfer destination");
        uint32_t count{};
        const auto formats = INSTANCE(vkGetPhysicalDeviceSurfaceFormatsKHR);
        Check(formats(gpu, surface, &count, nullptr), "Count surface formats");
        if (!count) throw std::runtime_error("No surface formats");
        std::vector<VkSurfaceFormatKHR> choices(count);
        Check(formats(gpu, surface, &count, choices.data()), "Read surface formats");
        const auto format = choices.front();
        VkSwapchainCreateInfoKHR create{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        create.surface = surface;
        create.minImageCount = caps.minImageCount;
        create.imageFormat = format.format == VK_FORMAT_UNDEFINED ? VK_FORMAT_R8G8B8A8_UNORM : format.format;
        create.imageColorSpace = format.colorSpace;
        create.imageExtent = caps.currentExtent;
        if (create.imageExtent.width == UINT32_MAX) {
            create.imageExtent = {std::clamp(1280u, caps.minImageExtent.width, caps.maxImageExtent.width),
                                  std::clamp(720u, caps.minImageExtent.height, caps.maxImageExtent.height)};
        }
        create.imageArrayLayers = 1;
        create.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        create.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        create.preTransform = caps.currentTransform;
        const auto alpha = caps.supportedCompositeAlpha;
        create.compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(alpha & (~alpha + 1));
        create.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        create.clipped = VK_TRUE;
        Check(DEVICE(vkCreateSwapchainKHR)(device, &create, nullptr, &swapchain), "Create Switch swapchain");
        const auto getImages = DEVICE(vkGetSwapchainImagesKHR);
        Check(getImages(device, swapchain, &count, nullptr), "Count swapchain images");
        std::vector<VkImage> images(count);
        Check(getImages(device, swapchain, &count, images.data()), "Read swapchain images");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        Check(DEVICE(vkCreateFence)(device, &fence, nullptr, &acquired), "Create acquire fence");
        uint32_t index{};
        Check(DEVICE(vkAcquireNextImageKHR)(device, swapchain, 2000000000, VK_NULL_HANDLE, acquired, &index), "Acquire swapchain image");
        Check(DEVICE(vkWaitForFences)(device, 1, &acquired, VK_TRUE, 2000000000), "Wait for acquired image");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = pool;
        allocate.commandBufferCount = 1;
        VkCommandBuffer command{};
        Check(DEVICE(vkAllocateCommandBuffers)(device, &allocate, &command), "Allocate present commands");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(DEVICE(vkBeginCommandBuffer)(command, &begin), "Begin present commands");
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = images.at(index);
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        const auto transition = DEVICE(vkCmdPipelineBarrier);
        transition(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkFormatProperties sourceFormat{}, targetFormat{};
        const auto formatProperties = INSTANCE(vkGetPhysicalDeviceFormatProperties);
        formatProperties(gpu, VK_FORMAT_R8G8B8A8_UNORM, &sourceFormat);
        formatProperties(gpu, create.imageFormat, &targetFormat);
        if (!(sourceFormat.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) ||
            !(targetFormat.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT))
            throw std::runtime_error("Swapchain format does not support raster blit");
        VkImageBlit blit{};
        blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(rasterSize), static_cast<int32_t>(rasterSize), 1};
        blit.dstOffsets[1] = {static_cast<int32_t>(create.imageExtent.width),
                              static_cast<int32_t>(create.imageExtent.height), 1};
        DEVICE(vkCmdBlitImage)(command, rendered, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               barrier.image, barrier.newLayout, 1, &blit, VK_FILTER_NEAREST);
        barrier.oldLayout = barrier.newLayout;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = 0;
        transition(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                   0, 0, nullptr, 0, nullptr, 1, &barrier);
        Check(DEVICE(vkEndCommandBuffer)(command), "End present commands");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        Check(DEVICE(vkQueueSubmit)(queue, 1, &submit, VK_NULL_HANDLE), "Submit swapchain blit");
        Check(DEVICE(vkQueueWaitIdle)(queue), "Wait for swapchain blit");
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.swapchainCount = 1;
        present.pSwapchains = &swapchain;
        present.pImageIndices = &index;
        Check(DEVICE(vkQueuePresentKHR)(queue, &present), "Present Switch frame");
        svcSleepThread(250000000);
        Report("PASS: raster output presented via Switch VI swapchain (%ux%u).\n",
               create.imageExtent.width, create.imageExtent.height);
        cleanup();
    } catch (...) {
        cleanup();
        throw;
    }
#undef INSTANCE
#undef DEVICE
}

void Probe(bool present) {
    VkInstance instance{};
    VkDevice device{};
    VkCommandPool pool{};
#define INSTANCE(name) Require(reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name)), #name)
#define DEVICE(name) Require(reinterpret_cast<PFN_##name>(deviceProc(device, #name)), #name)
    PFN_vkDestroyInstance destroyInstance{};
    PFN_vkDestroyDevice destroyDevice{};
    PFN_vkDestroyCommandPool destroyPool{};
    const auto cleanup = [&] {
        if (pool && destroyPool) destroyPool(device, pool, nullptr);
        if (device && destroyDevice) destroyDevice(device, nullptr);
        if (instance && destroyInstance) destroyInstance(instance, nullptr);
    };
    try {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "OpenPAL4 Vulkan probe";
        app.apiVersion = VK_API_VERSION_1_2;
        VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        create.pApplicationInfo = &app;
        const char* instanceExtensions[]{VK_KHR_SURFACE_EXTENSION_NAME, VK_NN_VI_SURFACE_EXTENSION_NAME};
        if (present) {
            create.enabledExtensionCount = 2;
            create.ppEnabledExtensionNames = instanceExtensions;
        }
        Check(INSTANCE(vkCreateInstance)(&create, nullptr, &instance), "Vulkan 1.2 instance");
        destroyInstance = INSTANCE(vkDestroyInstance);
        const auto enumerate = INSTANCE(vkEnumeratePhysicalDevices);
        uint32_t count{};
        Check(enumerate(instance, &count, nullptr), "Enumerate devices");
        if (!count) throw std::runtime_error("No Vulkan device");
        std::vector<VkPhysicalDevice> devices(count);
        Check(enumerate(instance, &count, devices.data()), "Read devices");
        const auto gpu = devices.front();
        VkPhysicalDeviceProperties props{};
        INSTANCE(vkGetPhysicalDeviceProperties)(gpu, &props);
        Report("%s | Vulkan %u.%u.%u\n", props.deviceName,
            VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion), VK_VERSION_PATCH(props.apiVersion));
        if (props.apiVersion < VK_API_VERSION_1_2) throw std::runtime_error("GPU below Vulkan 1.2");
        const auto getQueues = INSTANCE(vkGetPhysicalDeviceQueueFamilyProperties);
        getQueues(gpu, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        getQueues(gpu, &count, families.data());
        const auto graphics = std::find_if(families.begin(), families.end(), [](const auto& family) {
            return family.queueCount && (family.queueFlags & VK_QUEUE_GRAPHICS_BIT);
        });
        if (graphics == families.end()) throw std::runtime_error("No graphics queue");
        const auto index = static_cast<uint32_t>(graphics - families.begin());
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = index;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        const char* swapchainExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        if (present) {
            deviceInfo.enabledExtensionCount = 1;
            deviceInfo.ppEnabledExtensionNames = &swapchainExtension;
        }
        const auto deviceProc = INSTANCE(vkGetDeviceProcAddr);
        Check(INSTANCE(vkCreateDevice)(gpu, &deviceInfo, nullptr, &device), "Graphics device");
        destroyDevice = DEVICE(vkDestroyDevice);
        destroyPool = DEVICE(vkDestroyCommandPool);
        {
            const auto enumerateExtensions = INSTANCE(vkEnumerateDeviceExtensionProperties);
            uint32_t extensionCount{};
            Check(enumerateExtensions(gpu, nullptr, &extensionCount, nullptr), "Count device extensions");
            std::vector<VkExtensionProperties> extensions(extensionCount);
            Check(enumerateExtensions(gpu, nullptr, &extensionCount, extensions.data()), "Read device extensions");
            for (const char* name : {"VK_KHR_swapchain", "VK_KHR_acceleration_structure",
                                    "VK_KHR_ray_tracing_pipeline", "VK_KHR_ray_query"}) {
                const bool found = std::any_of(extensions.begin(), extensions.end(),
                    [name](const auto& extension) { return std::strcmp(name, extension.extensionName) == 0; });
                Report("%s: %s\n", name, found ? "advertised" : "absent");
            }
            const auto createModule = DEVICE(vkCreateShaderModule);
            const auto destroyModule = DEVICE(vkDestroyShaderModule);
            const auto validate = [&](const uint32_t* code, size_t bytes, const char* stage) {
                VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                info.codeSize = bytes;
                info.pCode = code;
                VkShaderModule module{};
                Check(createModule(device, &info, nullptr, &module), stage);
                destroyModule(device, module, nullptr);
            };
            validate(atomic_basic_vert, sizeof(atomic_basic_vert), "PAL4 atomic_basic.vert module");
            validate(atomic_basic_frag, sizeof(atomic_basic_frag), "PAL4 atomic_basic.frag module");
        }
        VkQueue queue{};
        DEVICE(vkGetDeviceQueue)(device, index, 0, &queue);
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.queueFamilyIndex = index;
        Check(DEVICE(vkCreateCommandPool)(device, &poolInfo, nullptr, &pool), "Command pool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = pool;
        allocate.commandBufferCount = 1;
        VkCommandBuffer command{};
        Check(DEVICE(vkAllocateCommandBuffers)(device, &allocate, &command), "Command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        Check(DEVICE(vkBeginCommandBuffer)(command, &begin), "Begin commands");
        DEVICE(vkCmdPipelineBarrier)(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 0, nullptr);
        Check(DEVICE(vkEndCommandBuffer)(command), "End commands");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        Check(DEVICE(vkQueueSubmit)(queue, 1, &submit, VK_NULL_HANDLE), "Submit graphics queue");
        Check(DEVICE(vkQueueWaitIdle)(queue), "Wait for GPU");
        const auto presentRaster = [&](VkImage raster, uint32_t rasterSize) {
            Report("PASS: atomic textured depth draw and GPU readback.\n");
            if (present) PresentFrame(instance, gpu, device, deviceProc, queue, index, pool, raster, rasterSize);
        };
        RunOffscreenDraw(instance, gpu, device, queue, pool, presentRaster);
        cleanup();
    } catch (...) {
        cleanup();
        throw;
    }
#undef INSTANCE
#undef DEVICE
}
}

int main(int argc, char** argv) {
    const bool auto_return = argc > 1 && std::strcmp(argv[1], "--return-to-dev-launcher") == 0;
    log_file = std::fopen("sdmc:/switch/pal4-vulkan-probe/latest.log", "w");
    if (auto_return && envHasNextLoad()) {
        constexpr auto launcher = "sdmc:/switch/pal4-dev/pal4_dev_launcher.nro";
        const Result result = envSetNextLoad(launcher, launcher);
        if (R_FAILED(result)) Report("Could not schedule launcher return: %08x\n", result);
    }
    if (!auto_return) consoleInit(nullptr);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad{};
    padInitializeDefault(&pad);
    Report("OpenPAL4 Switch Vulkan probe\n");
    if (!log_file) std::puts("Could not open latest.log");
    try { Probe(auto_return); }
    catch (const std::exception& error) { Report("FAIL: %s\n", error.what()); }
    if (log_file) std::fclose(log_file);
    if (auto_return) return 0;
    std::puts("Press + to exit.");
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
}
