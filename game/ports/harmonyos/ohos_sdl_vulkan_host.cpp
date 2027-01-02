// HarmonyOS SDL/Vulkan surface host.
// Follows the Android port's structure: SDL2 window + injected Vulkan surface
// callback, implemented with VK_OHOS_surface / vkCreateSurfaceOHOS.
#include "sdl_vulkan_surface.h"
#include "sdl_vulkan_host.h"
#include <SDL.h>
#include <SDL_vulkan.h>
#include <vulkan/vulkan_ohos.h>
#include <native_window/external_window.h>
#include <dlfcn.h>
#include <hilog/log.h>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0xD004200
#define LOG_TAG "PAL4/Vulkan"

namespace pal4::vulkan {
namespace {
// SDL3 owns the OHOS XComponent and exposes the OHNativeWindow through a
// window property. SDL2 compatibility (sdl2-compat) does not wrap this API,
// so resolve SDL3's symbols from the already loaded libSDL3.so at runtime.
using GetWindowPropertiesFn = Uint32 (*)(SDL_Window*);
using GetPointerPropertyFn = void* (*)(Uint32, const char*, void*);

void* ResolveSdl3Symbol(const char* name) {
    if (void* symbol = dlsym(RTLD_DEFAULT, name)) return symbol;
    // SDL3 can be loaded with RTLD_LOCAL by the OHOS XComponent backend, which
    // hides its symbols from RTLD_DEFAULT. Resolve them from the loaded module.
    static void* sdl3 = dlopen("libSDL3.so", RTLD_NOW | RTLD_NOLOAD);
    if (!sdl3) sdl3 = dlopen("libSDL3.so", RTLD_NOW);
    return sdl3 ? dlsym(sdl3, name) : nullptr;
}

OHNativeWindow* OhosNativeWindowFromSdl(SDL_Window* window) {
    auto* getProps = reinterpret_cast<GetWindowPropertiesFn>(
        ResolveSdl3Symbol("SDL_GetWindowProperties"));
    auto* getPtr = reinterpret_cast<GetPointerPropertyFn>(
        ResolveSdl3Symbol("SDL_GetPointerProperty"));
    if (!getProps || !getPtr) {
        OH_LOG_Print(LOG_APP, LOG_WARN, LOG_DOMAIN, LOG_TAG,
                     "%{public}s", "SDL3 window property API unavailable");
        return nullptr;
    }
    const Uint32 props = getProps(window);
    if (props == 0) return nullptr;
    return static_cast<OHNativeWindow*>(
        getPtr(props, "SDL.window.openharmony.window", nullptr));
}

VkSurfaceKHR CreateOhosSurfaceForWindow(VkInstance instance, SDL_Window* window) {
    auto* nativeWindow = OhosNativeWindowFromSdl(window);
    if (nativeWindow) {
        // A reduced-resolution swapchain must be scaled by the compositor to
        // cover the XComponent. Without SCALE_TO_WINDOW the surface freezes
        // until a buffer matching the exact window extent is presented.
        const int32_t scalingResult = OH_NativeWindow_NativeWindowSetScalingModeV2(
            nativeWindow, OH_SCALING_MODE_SCALE_TO_WINDOW_V2);
        OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                     "OHNativeWindow scaling mode=%d result=%d",
                     static_cast<int>(OH_SCALING_MODE_SCALE_TO_WINDOW_V2), scalingResult);
        VkSurfaceCreateInfoOHOS info{VK_STRUCTURE_TYPE_SURFACE_CREATE_INFO_OHOS};
        info.window = nativeWindow;
        VkSurfaceKHR result{};
        const VkResult status = vkCreateSurfaceOHOS(instance, &info, nullptr, &result);
        if (status == VK_ERROR_SURFACE_LOST_KHR) return VK_NULL_HANDLE;
        if (status != VK_SUCCESS) {
            throw std::runtime_error("vkCreateSurfaceOHOS: " + std::to_string(status));
        }
        OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                     "%{public}s", "vkCreateSurfaceOHOS succeeded");
        return result;
    }
    VkSurfaceKHR surface{};
    if (!SDL_Vulkan_CreateSurface(window, instance, &surface)) {
        throw std::runtime_error(std::string("SDL Vulkan surface: ") + SDL_GetError());
    }
    OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                 "%{public}s", "SDL_Vulkan_CreateSurface fallback succeeded");
    return surface;
}
} // namespace

unsigned ReadRangeEnv(const char* name, unsigned fallback, unsigned min, unsigned max) {
    if (const char* value = std::getenv(name); value && *value) {
        const int parsed = std::atoi(value);
        if (parsed >= static_cast<int>(min) && parsed <= static_cast<int>(max))
            return static_cast<unsigned>(parsed);
    }
    return fallback;
}

std::unique_ptr<Host> CreateSdlHost(SDL_Window* window, RenderPreferences settings) {
    if (!window) throw std::invalid_argument("HarmonyOS Vulkan host requires an SDL window");
    // Mate 60's full-screen XComponent is 2688x1216 (~3.27 Mpx), over 4x the
    // 1280x720 design target. Render at a reduced swapchain resolution and let
    // the OHOS compositor scale it to the full display; cap the presentation
    // rate so the CPU/GPU have headroom for Bink playback and scene simulation.
    const unsigned scalePercent = ReadRangeEnv("PAL4_RENDER_SCALE", 50, 25, 100);
    const unsigned defaultFps = settings.frameRateLimit ? settings.frameRateLimit : 30;
    const unsigned fpsLimit = ReadRangeEnv("PAL4_FPS_LIMIT", defaultFps, 0, 120);
    const unsigned anisotropy = settings.anisotropy ? settings.anisotropy : 1;
    // [PAL4_OHOS 路线] 由主程序注入沙箱缓存路径；加载上次编译的 VkPipelineCache，
    // 显著缩短重新安装或更新 HAP 后的首次着色器编译耗时。
    const char* cachePath = std::getenv("PAL4_PIPELINE_CACHE");
    auto host = CreateSdlSurfaceHost(window, HostPolicy{
        .apiVersion = VK_API_VERSION_1_1,
        .recoverSurfaceLoss = true,
        .compositorHandlesOrientation = true,
        .followDrawableSize = true,
        .pipelineSceneSubmissions = true,
        .sceneAnisotropy = anisotropy,
        .frameRateLimit = fpsLimit,
        .renderScalePercent = scalePercent,
        .pipelineCachePath = cachePath ? std::filesystem::path(cachePath) : std::filesystem::path{}
    }, [window](VkInstance instance) { return CreateOhosSurfaceForWindow(instance, window); });
    const auto extent = host->extent();
    OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                 "Display: renderScale=%u fps_limit=%u anisotropy=%u swapchain=%ux%u",
                 scalePercent, fpsLimit, anisotropy, extent.width, extent.height);
    return host;
}

void HandleSdlWindowEvent(Host& host, SDL_Window* window, const SDL_Event& event) {
    if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_RESTORED &&
        window && event.window.windowID == SDL_GetWindowID(window) && !host.HasSurface()) {
        host.SetSurfaceAvailable(true);
    }
    HandleSdlSurfaceResize(host, window, event);
}
}
