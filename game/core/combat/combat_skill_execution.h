#pragma once

#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/scripting/native_script_event_router.h"

#include <cstdint>
#include <memory>
#include <vector>
#include <functional>

namespace pal4 {
class RandomNumberGenerator;
}

namespace pal4::portable {
class ICombatActorEventDispatcher;
class CombatPropertyChainOwner;
class CombatMonsterStateEvents;
class CombatActorEffectOwner;class CombatStageEntry;

// Executes the supported original SkillSystem callbacks against registered
// Combat actor models. The SkillSystem owner and registry outlive this adapter.
class CombatSkillExecution final : public ICombatSkillExecutionCallbacks {
public:
    CombatSkillExecution(CombatSkillSystemOwner&, CombatActorRegistry&,
                         NativeScriptEventRouter&, RandomNumberGenerator&,
                         CombatMonsterStateEvents* state_events = nullptr);
    ~CombatSkillExecution();
    CombatSkillExecution(const CombatSkillExecution&) = delete;
    CombatSkillExecution& operator=(const CombatSkillExecution&) = delete;

    // Register after the registry/model is ready; retire before registry removal.
    // Retire releases this actor's skills and rejects live incoming contexts.
    void RegisterActor(std::uint32_t actor);
    void RetireActor(std::uint32_t actor);

    void ProcessSkill(std::int32_t skill_id,
        std::uint32_t context, std::uint32_t actor, std::uint32_t target);
    // Actor slot 268: immunity preview, then timed/permanent installation.
    void ApplySelfStatus(std::uint32_t actor,std::uint32_t skill_id);
    // Original 5897F0: skill pre/post actor hooks and target health refresh.
    void TriggerSkillForTarget(std::uint32_t actor,std::uint32_t skill_id,std::uint32_t target);
    void AdoptSelfSkill(std::uint32_t actor,std::uint32_t skill);
    // Original 589780: traverse this actor's actual permanent then timed
    // skills and process records whose TRIGER equals trigger.
    void ProcessActorSkillBatch(std::uint32_t actor, std::uint32_t trigger,
                                std::uint32_t target);
    // Rebuild through the registered Player and its real trigger-1 skills.
    std::int32_t RebuildPlayerStats(std::uint32_t actor);
    // Slot 584 re-adds original permanent Monster skills; teardown does not.
    void ResetMonsterSkills(std::uint32_t actor);
    void ResetPlayerSkills(std::uint32_t actor);
    std::int32_t RebuildMonsterStats(std::uint32_t actor);
    void CleanupActorSkills(std::uint32_t actor);
    void AdvanceTimedSkills(std::uint32_t actor,std::uint32_t elapsed);
    void BindActorEffects(CombatActorEffectOwner&);
    void UnbindActorEffects(CombatActorEffectOwner&);
    void BindConditionalRetirement(std::function<void(std::uint32_t)>);
    void UnbindConditionalRetirement();
    void BindOutcomeTargets(CombatStageEntry&);
    void UnbindOutcomeTargets(CombatStageEntry&);
    using DamageCallback=std::function<void(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)>;
    void BindSkillDamage(DamageCallback);
    void UnbindSkillDamage();
    void BindSkillEscape(std::function<void(std::uint32_t)>);
    void UnbindSkillEscape();
    using LootItemTransfer=std::function<void(std::uint32_t,std::int32_t)>;
    using LootMoneyTransfer=std::function<void(std::int32_t)>;
    void BindLootInventory(LootItemTransfer,LootMoneyTransfer);
    void UnbindLootInventory();
    // Original SendAddProperty notification; caller mutates Inventory first.
    void NotifyInventoryChange(std::uint32_t id,std::int32_t delta);
    [[nodiscard]] bool UsesActorEffects(const CombatActorEffectOwner&) const noexcept;
    void CleanupConditionalSkills(std::uint32_t actor,std::uint32_t group);
    // The original primary-state event can synchronously occur during skill dispatch.
    void CleanupConditionalSkillsFromEvent(std::uint32_t actor,std::uint32_t group);
    void ApplyDeathEvent(std::uint32_t actor);
    void BindReviveEvent(std::function<void(std::uint32_t)>);
    void UnbindReviveEvent();
    [[nodiscard]] std::uint32_t DeathEventDescriptor() const;
    [[nodiscard]] std::uint32_t SkillSystemAddress() const;
    [[nodiscard]] bool Uses(const CombatActorRegistry&,const CombatSkillSystemOwner&) const noexcept;
    [[nodiscard]] std::uint32_t FacetState(std::uint32_t actor) const;
    // Original skill-context WordAt64, in collection order.
    [[nodiscard]] std::vector<std::int32_t> StatusIconIds(std::uint32_t actor,bool permanent) const;
    std::uint32_t NotifyImmunityNormal(std::uint32_t actor);
    // Borrow the same chain used by skill callbacks; this owner retains it.
    [[nodiscard]] CombatPropertyChainOwner& Property(std::uint32_t actor);
    [[nodiscard]] std::uint32_t RandomDraws() const noexcept;
    // Event payload handles are valid only during the synchronous router callback.
    [[nodiscard]] std::vector<std::uint32_t> ReadEventPayload(
        std::uint32_t token) const;
    // Decode the first facet field of a live actor event payload.
    [[nodiscard]] std::uint32_t EventPayloadActor(std::uint32_t token) const;

    void ActorEvent(std::uint32_t slot, std::uint32_t actor,
                    std::uint32_t skill, std::uint32_t skill_id,
                    std::uint32_t target) override;
    void TargetEvent(std::uint32_t slot, std::uint32_t target,
                     std::uint32_t actor, std::uint32_t skill,
                     std::uint32_t skill_id) override;
    void InvokeCallback(std::uint32_t callback, std::uint32_t skill,
                        std::uint32_t context, std::uint32_t actor,
                        std::uint32_t target) override;

private:
    // Only the co-owned live stats domain may supply typed actor payloads.
    friend class ChapterCombatStatsActors;
    void BindReviveEvents(ICombatActorEventDispatcher&,CombatActorRegistry&,NativeScriptEventRouter&);
    void UnbindReviveEvents(ICombatActorEventDispatcher&) noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
