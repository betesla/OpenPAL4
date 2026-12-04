#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {
struct PalActorControlState;class NativePlayerManagerSession;class NativeMonsterManagerOwner;
class NativeEffectSceneSession;class NativeActorControlHazards;class NativeMilesSound2dRuntime;
struct NativeStatusModeUiServices {
    std::uint32_t manager{};
    std::function<void(bool)> show;
    std::function<std::uint32_t(std::string_view)> find;
    std::function<bool(std::uint32_t)> visible,in_range;
    std::function<void()> stop_monsters;
};
// Original state-mode rule with actual creating game owners and ordinary UI ports.
class NativeActorControlStatusMode final {
public:
    NativeActorControlStatusMode(PalActorControlState&,NativePlayerManagerSession&,NativeMonsterManagerOwner&,
        NativeEffectSceneSession&,NativeActorControlHazards&,NativeMilesSound2dRuntime&,NativeStatusModeUiServices);
    ~NativeActorControlStatusMode();
    std::uint32_t Activate(std::uint32_t);
    bool Poll();
private:
    class Runtime;std::unique_ptr<Runtime> runtime_;
};
}
