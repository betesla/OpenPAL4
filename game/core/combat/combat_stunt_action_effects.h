#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "core/effects/effect_playback.h"
namespace pal4 { class IStuntTaskRuntime; class IStuntActionProcessRuntime; class NativeScriptEventRouter; }
namespace pal4::portable {
class CombatActorRegistry;class CombatActorEffectOwner;class EffectPlayback;class ObjectMemory;class CombatEffectMessageOwner;
// One live StuntAction child. All borrowed owners and the shared stunt runtime
// must outlive this object and its synchronous effect callbacks.
class CombatStuntActionEffects final {
public:
    using Ready=std::function<bool(std::uint32_t)>;
    using RequireSystem=std::function<void()>;
    using ReadWord=std::function<std::uint32_t(std::uint32_t)>;
    using EventActor=std::function<std::uint32_t(std::uint32_t)>;
    using CallActor=std::function<std::uint32_t(std::uint32_t,std::uint32_t,std::uint32_t)>;
    using ActorImage=std::function<std::uint32_t(std::uint32_t)>;
    using SameStage=std::function<std::vector<std::uint32_t>(std::uint32_t)>;
    CombatStuntActionEffects(ObjectMemory&,CombatActorRegistry&,CombatActorEffectOwner&,
        EffectPlayback&,CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,pal4::IStuntTaskRuntime&,std::uint32_t child,std::uint32_t record,
        std::uint32_t target_kind,std::string effect,std::string hook,Ready,RequireSystem,
        ReadWord,EventActor,CallActor,ActorImage,SameStage={});
    ~CombatStuntActionEffects();
    CombatStuntActionEffects(const CombatStuntActionEffects&)=delete;
    CombatStuntActionEffects& operator=(const CombatStuntActionEffects&)=delete;
    bool AttachedEffectMessage(EffectPlayback::Handle,std::string_view);
    pal4::IStuntActionProcessRuntime& Runtime() noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
