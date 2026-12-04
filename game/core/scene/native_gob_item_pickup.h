#pragma once
#include <cstdint>
#include <functional>
namespace pal4 {
class NativeGobObjectImage;
class NativeBaseObjectMemory;
class NativeInventorySession;
class IScriptInventoryChangeRuntime;
struct NativeGobItemPickupServices {
    NativeInventorySession* inventory{};
    IScriptInventoryChangeRuntime* hints{};
    std::function<void(std::uint32_t,float)> queue_disappearance;
    std::function<std::uint32_t()> refresh_minimap;
};
// Original GOB type7 virtual+0x50, using retained XML and live inventory.
std::uint32_t TriggerNativeGobItemPickup(NativeGobObjectImage&,NativeBaseObjectMemory&,
    NativeGobItemPickupServices,std::uint32_t context);
}
