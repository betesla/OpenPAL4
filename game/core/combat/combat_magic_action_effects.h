#pragma once
#include "core/effects/effect_playback.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace pal4 {class NativeScriptEventRouter;class IMagicActionProcessRuntime;class ICastMagicTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;class CombatActorRegistry;class CombatActorEffectOwner;class CombatEffectMessageOwner;
class CombatMagicActionEffects final {
public:
    using Ready=std::function<bool(std::uint32_t)>;using RequireSystem=std::function<void()>;
    using ReadWord=std::function<std::uint32_t(std::uint32_t)>;using EventActor=ReadWord;
    using ActorImage=ReadWord;using SameStage=std::function<std::vector<std::uint32_t>(std::uint32_t)>;
    CombatMagicActionEffects(ObjectMemory&,CombatActorRegistry&,CombatActorEffectOwner&,EffectPlayback&,
        CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,pal4::ICastMagicTaskRuntime&,
        std::uint32_t child,std::uint32_t record,std::uint32_t kind,std::string effect,std::string hook,
        Ready,RequireSystem,ReadWord,EventActor,ActorImage,SameStage);
    ~CombatMagicActionEffects();
    [[nodiscard]] pal4::IMagicActionProcessRuntime& Runtime()noexcept;
    bool AttachedEffectMessage(EffectPlayback::Handle,std::string_view);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
