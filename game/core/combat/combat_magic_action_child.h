#pragma once
#include "core/combat/combat_cast_magic_effect.h"
#include <functional>
#include <memory>
#include <string>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ObjectMemory;class CombatActorRegistry;class CombatSkillSystemOwner;class CombatSkillExecution;
class CombatMagicActorEvents;class CombatPlayerStateEvents;class CombatMonsterStateEvents;
class ICombatNormalAttackActorServices;class ICombatReactionTasks;class CombatActorEffectOwner;
class CombatActorStartMotion;class EffectPlayback;class CombatMessageActionOwner;class CombatEffectMessageOwner;
class CombatNormalAttackProbability;class CombatStageEntry;class CombatFormulaCatalog;
class CombatMagicActionChild final {
public:
    using ResetPlayerModel=std::function<void(std::uint32_t)>;
    using ImpactObserver=std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)>;
    CombatMagicActionChild(ObjectMemory&,CombatActorRegistry&,CombatSkillSystemOwner&,CombatSkillExecution&,
        CombatMagicActorEvents&,CombatPlayerStateEvents&,CombatMonsterStateEvents&,ICombatNormalAttackActorServices&,
        ICombatReactionTasks&,CombatActorEffectOwner&,CombatActorStartMotion&,EffectPlayback&,CombatMessageActionOwner&,
        CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,CombatNormalAttackProbability&,CombatStageEntry&,
        const CombatFormulaCatalog&,float&,std::uint32_t child,std::uint32_t record,CombatCastMagicRecord,
        std::uint32_t source,std::uint32_t target,std::string animation,std::string effect,std::string hook,ResetPlayerModel,ImpactObserver);
    ~CombatMagicActionChild();
    void Start();bool Complete();void Tick();void SyncAttachments();void Stop();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
