#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

int main() {
    const VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr,
        "PAL4 Vulkan capability probe", 1, "PAL4", 1, VK_API_VERSION_1_2};
    const VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0,
        &application, 0, nullptr, 0, nullptr};
    VkInstance instance{};
    VkResult result = vkCreateInstance(&create, nullptr, &instance);
    if (result != VK_SUCCESS) {
        std::cerr << "vkCreateInstance failed: " << result << '\n';
        return 1;
    }
    std::uint32_t count{};
    result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (result != VK_SUCCESS || !count) {
        std::cerr << "No Vulkan physical device: " << result << '\n';
        vkDestroyInstance(instance, nullptr);
        return 1;
    }
    std::vector<VkPhysicalDevice> devices(count);
    result = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    if (result != VK_SUCCESS) {
        std::cerr << "vkEnumeratePhysicalDevices failed: " << result << '\n';
        vkDestroyInstance(instance, nullptr);
        return 1;
    }
    bool supported = false;
    for (auto device : devices) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device, &properties);
        std::uint32_t extensionCount{};
        result = vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
        if (result != VK_SUCCESS) continue;
        std::vector<VkExtensionProperties> extensions(extensionCount);
        result = vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());
        if (result != VK_SUCCESS) continue;
        const auto has = [&](const char* name) {
            return std::any_of(extensions.begin(), extensions.end(),
                [&](const auto& ext) { return std::strcmp(ext.extensionName, name) == 0; });
        };
        VkPhysicalDeviceBufferDeviceAddressFeatures address{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
        VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
        VkPhysicalDeviceRayTracingPipelineFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR};
        VkPhysicalDeviceRayQueryFeaturesKHR query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &address; address.pNext = &acceleration; acceleration.pNext = &ray; ray.pNext = &query;
        vkGetPhysicalDeviceFeatures2(device, &features);
        const bool hardware = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
            properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        const bool extensionsOk = has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
            has(VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
            has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) && has(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        const bool ready = hardware && properties.apiVersion >= VK_API_VERSION_1_2 && extensionsOk &&
            address.bufferDeviceAddress && acceleration.accelerationStructure && query.rayQuery;
        std::cout << properties.deviceName << ": Vulkan " << VK_VERSION_MAJOR(properties.apiVersion)
                  << '.' << VK_VERSION_MINOR(properties.apiVersion) << ", hardware=" << hardware
                  << ", extensions=" << extensionsOk << ", buffer_address=" << address.bufferDeviceAddress
                  << ", acceleration_structure=" << acceleration.accelerationStructure
                  << ", ray_query=" << query.rayQuery << ", ray_pipeline=" << ray.rayTracingPipeline
                  << ", eligible=" << ready << '\n';
        supported |= ready;
    }
    vkDestroyInstance(instance, nullptr);
    return supported ? 0 : 2;
}
