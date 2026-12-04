#pragma once
#include "core/characters/player_display_settings.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct RwCamera;
struct RwRaster;
namespace pal4 {
struct NativeDisplayCamera {
    RwCamera* camera{};
    // Update only owner caches after the same live camera receives new rasters.
    // Called again with the original rasters if the transaction rolls back.
    // Must not throw: rollback and destruction also restore these owner caches.
    std::function<void(RwRaster*,RwRaster*,float,float)> cache;
};
struct NativeDisplayDeviceHooks {
    std::function<void()> lost,restored;
};
struct NativePlayerDisplayResult {
    bool success{},recovery_failed{};
    std::string message;
    portable::PlayerDisplaySettings actual;
};
// Called only at an idle application-frame boundary, never from a UI event or
// between RwCameraBeginUpdate/EndUpdate. Public RW owns D3D9 reset/recovery.
class NativePlayerDisplay final {
public:
    NativePlayerDisplay(std::uintptr_t window,std::filesystem::path config);
    portable::PlayerDisplaySettings Current() const;
    portable::PlayerDisplaySettings Saved() const;
    std::vector<portable::PlayerDisplayMode> Modes() const;
    std::vector<portable::PlayerMonitor> Monitors() const;
    // Let the selected client resolution exceed the desktop's default tracking
    // limit (the window frame itself adds pixels outside the client).
    bool HandleWindowMessage(std::uint32_t message,std::uintptr_t lparam) const noexcept;
    NativePlayerDisplayResult Apply(const portable::PlayerDisplaySettings&,
        const std::vector<NativeDisplayCamera>&,const NativeDisplayDeviceHooks&);
private:
    std::uintptr_t window_{};
    std::filesystem::path config_;
    portable::PlayerDisplaySettings current_;
    int sizing_width_{},sizing_height_{};
};
}
