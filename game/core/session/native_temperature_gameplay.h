#pragma once
#include <functional>
#include <memory>
#include <array>
#include <cstdint>
namespace pal4 {
class NativeTemperatureManagerOwner;class NativePlayerManagerSession;class NativeBaseObjectMemory;
class NativeCameraManagerOwner;class IUiTextImageOverlayRuntime;
struct NativeTemperatureUiServices {
    std::function<void(float)> position;
    std::function<std::array<float,2>(const std::array<float,2>&)> coordinates;
};
// Short-lived adapter; original TemperatureManager owns rates, bands and effects.
class NativeTemperatureGameplay final {
public:
    NativeTemperatureGameplay(NativeTemperatureManagerOwner&,NativePlayerManagerSession&,
        NativeBaseObjectMemory&,NativeCameraManagerOwner&,IUiTextImageOverlayRuntime&,NativeTemperatureUiServices);
    ~NativeTemperatureGameplay();
    void Update(float);
private:
    class Runtime;std::unique_ptr<Runtime> runtime_;
};
}
