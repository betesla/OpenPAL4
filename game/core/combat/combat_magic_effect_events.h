#pragma once
#include "core/effects/effect_playback.h"
#include <memory>
namespace pal4 {class NativeScriptEventRouter;class IMagicActionProcessRuntime;class ICastMagicTaskRuntime;}
namespace pal4::portable {
class CombatEffectMessageOwner;
// Routes only registered actual effect handles while the child is live.
class CombatMagicEffectEvents final {
public:
    CombatMagicEffectEvents(EffectPlayback&,CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,
                           pal4::IMagicActionProcessRuntime&,pal4::ICastMagicTaskRuntime&);
    ~CombatMagicEffectEvents();
    void Register(std::uint32_t task,EffectPlayback::Handle,std::uint32_t token);
    void Unregister(std::uint32_t task) noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
