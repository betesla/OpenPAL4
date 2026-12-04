#pragma once

#include <windows.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4 {

struct NativeDisplayTarget final {
    std::string device;
    RECT bounds{};
};

inline std::string PrimaryNativeDisplayDevice() {
    for(DWORD index=0;;++index){
        DISPLAY_DEVICEA device{};device.cb=sizeof(device);
        if(!EnumDisplayDevicesA(nullptr,index,&device,0u))break;
        if((device.StateFlags&DISPLAY_DEVICE_ACTIVE) && (device.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE))
            return device.DeviceName;
    }
    throw std::runtime_error("PAL4 primary display is unavailable");
}

inline std::string DefaultNativeDisplayDevice() {
    // Re-resolve after display reconfiguration instead of retaining a device
    // number whose mode or primary status may have changed since startup.
    return [] {
        std::string secondary;
        std::string primary;
        std::string four_k;
        for (DWORD index = 0u;; ++index) {
            DISPLAY_DEVICEA device{};
            device.cb = sizeof(device);
            if (!EnumDisplayDevicesA(nullptr, index, &device, 0u)) break;
            if ((device.StateFlags & DISPLAY_DEVICE_ACTIVE) == 0u) continue;
            DEVMODEA mode{};
            mode.dmSize = sizeof(mode);
            if (!EnumDisplaySettingsExA(device.DeviceName,
                                        ENUM_CURRENT_SETTINGS, &mode, 0u))
                continue;
            if (mode.dmPelsWidth >= 3840u && mode.dmPelsHeight >= 2160u && four_k.empty())
                four_k = device.DeviceName;
            if ((device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0u) {
                primary = device.DeviceName;
                continue;
            }
            if (secondary.empty()) secondary = device.DeviceName;
        }
        if (!four_k.empty()) return four_k;
        if (!secondary.empty()) return secondary;
        if (!primary.empty()) return primary;
        throw std::runtime_error("PAL4 display is unavailable");
    }();
}

inline NativeDisplayTarget SelectNativeDisplayTarget(
    const std::string_view preferred_device = {}) {
    const std::string device_name = preferred_device.empty()
                                        ? DefaultNativeDisplayDevice()
                                        : std::string(preferred_device);
    DEVMODEA mode{};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsExA(device_name.c_str(),
                                ENUM_CURRENT_SETTINGS, &mode, 0u))
        throw std::runtime_error("PAL4 target display is unavailable");
    const auto left = mode.dmPosition.x;
    const auto top = mode.dmPosition.y;
    return {device_name,
            {left, top,
             left + static_cast<std::int32_t>(mode.dmPelsWidth),
             top + static_cast<std::int32_t>(mode.dmPelsHeight)}};
}

}  // namespace pal4
