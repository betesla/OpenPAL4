#pragma once
#include "core/combat/combat_attack_actions.h"
#include <memory>

namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class CombatActorRegistry;class CombatStageEntry;class ChapterCombatSystemOwner;
class CombatFormulaCatalog;class SoundServices;class ICombatNormalAttackEffects;
class CombatSkillExecution;class CombatActorStateQueries;class CombatSystemManagerEvents;
class EffectPlayback;class CombatEffectMessageOwner;
// Owns physical effect-message and per-task animation command adapters.
// Dependencies and bound attack owner outlive this object. Clear the attack
// queue before destroying this owner; its destructor unbinds the callbacks.
class CombatPhysicalServices final {
public:
    CombatPhysicalServices(CombatActorRegistry&,CombatStageEntry&,ChapterCombatSystemOwner&,
        const CombatFormulaCatalog&,SoundServices&,ICombatNormalAttackEffects&,
        CombatSkillExecution&,CombatActorStateQueries&,CombatSystemManagerEvents&,
        EffectPlayback&,float& frame_scale,NativeScriptEventRouter&,
        std::function<std::uint32_t()> random,CombatPhysicalActionServices actor_services);
    ~CombatPhysicalServices();
    CombatPhysicalServices(const CombatPhysicalServices&)=delete;
    CombatPhysicalServices& operator=(const CombatPhysicalServices&)=delete;
    void Bind(CombatAttackActions&);
    [[nodiscard]] bool OwnsEffectEvent(std::uint32_t token) const noexcept;
    CombatEffectMessageOwner& Messages() noexcept;
    [[nodiscard]] bool Uses(const CombatActorRegistry&,const ChapterCombatSystemOwner&,const EffectPlayback&) const noexcept;
    // Before the effect group's Advance, once per frame.
    void SyncAttachments();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
