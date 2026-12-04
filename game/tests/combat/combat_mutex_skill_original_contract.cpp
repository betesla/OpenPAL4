#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/scripting/native_script_event_router.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

// Run with a live Player that retained original Skill 17006 and its real
// attachment entry. The caller binds the same effect owner to execution.
void TestOriginalCombatMutexSkill(pal4::portable::CombatActorRegistry& actors,
    pal4::portable::CombatSkillExecution& execution,
    pal4::portable::CombatSkillSystemOwner& system,
    pal4::portable::CombatDeathStateReset& reset,
    pal4::portable::CombatMonsterStateEvents& state_events,
    pal4::NativeScriptEventRouter& router,std::uint32_t actor) {
    auto& skills=actors.Player(actor).Skills();
    const auto record=system.FindSkill(17006);
    if(!record || system.ReadSkillWord(record+60u)!=39u)
        throw std::logic_error("original Skill 17006 mutex group changed");
    const auto it=std::find_if(skills.Permanent().begin(),skills.Permanent().end(),
        [](const auto& item){return item.id==17006 && !item.tombstone;});
    if(it==skills.Permanent().end())throw std::logic_error("original permanent Skill 17006 is absent");
    const auto index=static_cast<std::size_t>(it-skills.Permanent().begin());
    const auto context=it->context;const auto count=skills.Permanent().size();
    auto& chain=execution.Property(actor);
    if(!chain.HasOnlyBase() || chain.QueryStatus(1u)!=0u)
        throw std::logic_error("mutex fixture requires a clean property chain");
    actors.Player(actor).WriteResetStateRaw(1u,1u);
    (void)chain.CreateStatus(1u,1u);
    unsigned events{};
    unsigned state_changes{};
    unsigned scalar_changes{};
    const auto previous_scalar=actors.Player(actor).ActorState().current[63u];
    const auto scalar_subscription=router.Subscribe(router.Key("re_attr_float_ext_changed"),1u,[&](std::uint32_t token){
        const auto values=execution.ReadEventPayload(token);
        if(values.size()!=3u || values[1]!=2u || values[2]!=previous_scalar ||
           actors.Player(actor).ActorState().current[63u]!=0u)
            throw std::logic_error("scalar change payload or write order mismatch");
        ++scalar_changes;
    });
    const auto state_subscription=router.Subscribe(router.Key("re_state_changed"),1u,[&](std::uint32_t token){
        if(!state_events.OwnsCurrentPayload(token))return;
        const auto& value=state_events.Record(token);
        if(value.actor==actor && value.index==1u && value.previous==1 && value.requested==0)++state_changes;
    });
    const auto subscription=router.Subscribe(router.Key("ae_remove_mutex_skill"),1u,[&](std::uint32_t token){
        const auto values=execution.ReadEventPayload(token);
        if(values.size()!=2u)throw std::logic_error("mutex notification payload mismatch");
        ++events;
    });
    try { reset.Reset(actor); }
    catch(...) { (void)router.Unsubscribe(subscription); (void)router.Unsubscribe(state_subscription); (void)router.Unsubscribe(scalar_subscription); throw; }
    if(!router.Unsubscribe(subscription))throw std::logic_error("mutex observer retirement");
    if(!router.Unsubscribe(state_subscription))throw std::logic_error("state observer retirement");
    const auto& entry=skills.Permanent().at(index);
    if(events!=0u || state_changes!=1u || !chain.HasOnlyBase() || chain.QueryStatus(1u)!=0u ||
       skills.Permanent().size()!=count || entry.tombstone || entry.id!=17006 || entry.context!=context ||
       actors.Player(actor).ActorState().permanent.at(index).skill_id!=17006)
        throw std::logic_error("permanent skill or context changed during reset");
    try { execution.ProcessActorSkillBatch(actor,1u,actor); }
    catch(...) { (void)router.Unsubscribe(scalar_subscription); throw; }
    if(!router.Unsubscribe(scalar_subscription))throw std::logic_error("scalar observer retirement");
    if(scalar_changes!=(std::bit_cast<float>(previous_scalar)==0.f?0u:1u))
        throw std::logic_error("scalar change event count mismatch");
    for(std::uint32_t variant=2u;variant<=4u;++variant) {
        actors.Player(actor).WriteResetStateRaw(1u,variant);
        (void)chain.CreateStatus(1u,variant);
        reset.Reset(actor);
        if(!chain.HasOnlyBase() || chain.QueryStatus(1u)!=0u)
            throw std::logic_error("Combat status variant reset failed");
    }
}
