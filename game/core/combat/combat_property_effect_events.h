#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;class IPropertyActionEventRuntime;}
namespace pal4::portable {
class ObjectMemory;class EffectPlayback;class CombatEffectMessageOwner;class CombatActorEffectOwner;
// Bridges the real attachment router event and playback finish/message streams
// to the original PropertyAction/CastPropertyAction effect callbacks.
class CombatPropertyEffectEvents final {
public:
 CombatPropertyEffectEvents(ObjectMemory&,EffectPlayback&,CombatEffectMessageOwner&,
   CombatActorEffectOwner&,pal4::NativeScriptEventRouter&,std::uint32_t child,unsigned kind,
   std::function<std::uint32_t(std::uint32_t)> actor_address);
 ~CombatPropertyEffectEvents();
 CombatPropertyEffectEvents(const CombatPropertyEffectEvents&)=delete;
 CombatPropertyEffectEvents& operator=(const CombatPropertyEffectEvents&)=delete;
 pal4::IPropertyActionEventRuntime& Runtime() noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
