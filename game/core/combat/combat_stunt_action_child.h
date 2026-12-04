#pragma once
#include "core/combat/combat_stunt_effect.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ObjectMemory;class CombatActorRegistry;class CombatSkillSystemOwner;class CombatSkillExecution;
class CombatActorActionEvents;class CombatStuntActorEvents;class CombatPlayerStateEvents;
class CombatMonsterStateEvents;class CombatActorEffectOwner;class EffectPlayback;
class CombatMessageActionOwner;class CombatEffectMessageOwner;class ICombatNormalAttackActorServices;
class ICombatReactionTasks;class CombatActorStartMotion;
class CombatStageEntry;class CombatFormulaCatalog;class CombatActorStateQueries;class Inventory;
struct CombatStuntGroupTargets {
    const CombatStageEntry* stage{};
    const CombatFormulaCatalog* formulas{};
    CombatActorStateQueries* states{};
    Inventory* inventory{};
};
// Owns the live subscriptions and effect state of one already-created shared
// StuntActionTask image. All borrowed owners and the task image outlive it.
class CombatStuntActionChild final {
public:
    using ResetPlayerModel=std::function<void(std::uint32_t)>;
    using ImpactObserver=std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)>;
    CombatStuntActionChild(ObjectMemory&,CombatActorRegistry&,CombatSkillSystemOwner&,CombatSkillExecution&,
        CombatActorActionEvents&,CombatStuntActorEvents&,CombatPlayerStateEvents&,CombatMonsterStateEvents&,
        ICombatNormalAttackActorServices&,ICombatReactionTasks&,CombatActorEffectOwner&,CombatActorStartMotion&,EffectPlayback&,
        CombatMessageActionOwner&,CombatEffectMessageOwner&,pal4::NativeScriptEventRouter&,float& frame_scale,
        std::uint32_t child,std::uint32_t record,CombatStuntEffectRecord,std::uint32_t source,std::uint32_t target,
        std::string animation,std::string target_effect,std::string target_hook,ResetPlayerModel,ImpactObserver={},CombatStuntGroupTargets={});
    ~CombatStuntActionChild();
    CombatStuntActionChild(const CombatStuntActionChild&)=delete;
    CombatStuntActionChild& operator=(const CombatStuntActionChild&)=delete;
    void Start();
    [[nodiscard]] bool Complete();
    void Tick();
    void SyncAttachments();
    void Stop();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
