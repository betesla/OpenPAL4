#include <windows.h>
#include "vulkan_surface_host.h"
#include <algorithm>
#include <array>
#include <filesystem>

#include <iostream>
#include <stdexcept>
#include <string>

#include "../../tests/vulkan/vulkan_host_test_util.h"

int main() {
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{}; windowClass.lpfnWndProc=DefWindowProcW; windowClass.hInstance=instance; windowClass.lpszClassName=L"Pal4VulkanHiddenTest";
    if (!RegisterClassW(&windowClass)) { std::cerr << "RegisterClassW failed\n"; return 1; }
    HWND window=CreateWindowExW(0, windowClass.lpszClassName, L"PAL4 Vulkan hidden test", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, instance, nullptr);
    if (!window) { std::cerr << "CreateWindowExW failed\n"; UnregisterClassW(windowClass.lpszClassName, instance); return 1; }
    int result=0;
    try {
        const std::array extensions{VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        pal4::vulkan::SurfaceHost host(extensions,[window](VkInstance vkInstance){
            VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
            info.hinstance=GetModuleHandleW(nullptr);info.hwnd=window;VkSurfaceKHR surface{};
            if(vkCreateWin32SurfaceKHR(vkInstance,&info,nullptr,&surface)!=VK_SUCCESS)
                throw std::runtime_error("create Win32 Vulkan surface failed");
            return surface;
        },[window]{RECT rect{};if(!GetClientRect(window,&rect))throw std::runtime_error("GetClientRect failed");
            return VkExtent2D{static_cast<std::uint32_t>(std::max<LONG>(0,rect.right-rect.left)),
                              static_cast<std::uint32_t>(std::max<LONG>(0,rect.bottom-rect.top))};},
            {.apiVersion=VK_API_VERSION_1_2});
        const pal4::vulkan::Host& sharedHost=host;
        if(sharedHost.frameSlotCount()!=1 || sharedHost.frameSlot()!=0 || sharedHost.LastGpuTiming().supported ||
           sharedHost.ResolveShaderPath("shaders/atomic_basic.vert.spv","combat_oldtv.frag.spv")!=
           std::filesystem::path("shaders/combat_oldtv.frag.spv"))
            throw std::logic_error("Vulkan surface host defaults do not match the shared contract");
        ClearFrame(host);
        if (!SetWindowPos(window, nullptr, 0, 0, 640, 480, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)) throw std::runtime_error("SetWindowPos failed");
        host.Resize();
        ClearFrame(host);
        std::cout << "Vulkan hidden window: clear/present and resize/present succeeded; extent="
                  << host.extent().width << 'x' << host.extent().height << '\n';
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result=1; }
    DestroyWindow(window); UnregisterClassW(windowClass.lpszClassName, instance);
    return result;
}
