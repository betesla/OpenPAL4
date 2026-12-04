#include "core/combat/combat_actor_death_lifecycle.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>

namespace pal4::portable {
void TestCombatPlayerDeathLifecycle(CombatActorDeathLifecycle& lifecycle,CombatActorRegistry& registry,
    CombatSystemManagerEvents& manager,ChapterCombatStatsActors& records,ChapterCombatSystemOwner& system,
    NativeScriptEventRouter& router,std::uint32_t victim,std::uint32_t cause){
    auto& model=registry.Player(victim);
    const auto skill_count=model.Skills().Timed().size()+model.Skills().Permanent().size();
    if(!skill_count || model.CurrentStat(7u)>0)
        throw std::logic_error("Player actor544 fixture requires dead HP and owned skills");
    unsigned calls{};const auto subscription=router.Subscribe(router.Key("ae_become_dead"),2,[&](std::uint32_t token){
        if(!records.OwnsCurrentPayload(token))return;
        if(records.Actor(token)!=victim || system.Memory().ReadDword(token+4u)!=0x80000000u+cause*0x1000u ||
           manager.ActionState(victim)!=4u)throw std::logic_error("Player actor544 death record mismatch");
        ++calls;
    });
    try{
        lifecycle.BecomeDead(victim,cause);
        if(calls!=1u || manager.ActionState(victim)!=4u || !model.Skills().Empty() ||
           !model.ActorState().permanent.empty() || model.CurrentStat(7u)>0)
            throw std::logic_error("Player actor544 skill cleanup or death lifecycle failed");
    }catch(...){(void)router.Unsubscribe(subscription);throw;}
    if(!router.Unsubscribe(subscription))throw std::logic_error("Player actor544 observer retirement");
}
// Caller supplies the actual validated reset/alpha service and a dead-HP Monster.
void TestCombatActorDeathLifecycle(CombatActorDeathLifecycle& lifecycle,CombatActorRegistry& registry,
    CombatSystemManagerEvents& manager,ChapterCombatStatsActors& records,ChapterCombatSystemOwner& system,
    NativeScriptEventRouter& router,std::uint32_t victim,std::uint32_t cause){
    auto& model=registry.Monster(victim);
    if(model.Id()!=2501 || model.CurrentStat(7u)>0 || model.HealthState()!=3)
        throw std::logic_error("actor544 fixture requires the real dead-HP Monster 2501");
    unsigned calls{};const auto subscription=router.Subscribe(router.Key("ae_become_dead"),2,[&](std::uint32_t token){
        if(!records.OwnsCurrentPayload(token))return;
        if(records.Actor(token)!=victim || system.Memory().ReadDword(token+4u)!=0x80000000u+cause*0x1000u ||
           manager.ActionState(victim)!=4u)throw std::logic_error("actor544 typed death record mismatch");
        ++calls;
    });
    try{
        lifecycle.BecomeDead(victim,cause);
        if(calls!=1u || manager.ActionState(victim)!=4u || model.HealthState()!=3 || !model.Skills().Empty())
            throw std::logic_error("actor544 base lifecycle did not complete");
    }catch(...){(void)router.Unsubscribe(subscription);throw;}
    if(!router.Unsubscribe(subscription))throw std::logic_error("actor544 test observer retirement");
}
}
