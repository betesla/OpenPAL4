#pragma once
#include "core/effects/effect_playback.h"
#include <cstdint>
#include <memory>

namespace pal4 {
class IStuntActionProcessRuntime;
class IStuntTaskRuntime;
class NativeScriptEventRouter;
}
namespace pal4::portable {
class CombatEffectMessageOwner;
// The playback and both shared runtimes must outlive this subscription.
// The caller owns the effect, task, and Cast/Target configuration and must
// unregister before destroying the task or its effect configuration.
class CombatStuntEffectEvents final {
public:
    CombatStuntEffectEvents(EffectPlayback&,CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,
                            pal4::IStuntActionProcessRuntime&,pal4::IStuntTaskRuntime&);
    ~CombatStuntEffectEvents();
    CombatStuntEffectEvents(const CombatStuntEffectEvents&)=delete;
    CombatStuntEffectEvents& operator=(const CombatStuntEffectEvents&)=delete;
    // effect_token is the runtime's configured EffectHandle representation.
    void Register(std::uint32_t task,EffectPlayback::Handle effect,std::uint32_t effect_token);
    void Unregister(std::uint32_t task) noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
