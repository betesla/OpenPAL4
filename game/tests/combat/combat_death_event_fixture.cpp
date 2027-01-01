#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/scripting/native_script_event_router.h"
#include "core/mods/rule.h"
#include <stdexcept>

namespace pal4::portable {
void TestCombatDeathEvent(CombatSkillExecution& execution,CombatMonsterModel& monster,
                          CombatMonsterStateEvents& events,NativeScriptEventRouter& router,
                          std::uint32_t actor) {
    (void)monster.SetHealthState(1u);
    unsigned calls{};
    const auto subscription=router.Subscribe(router.Key("me_state_changed"),2,[&](std::uint32_t token){
        if(!router.CurrentTypedPayloadOwner())return;
        const auto& record=events.Record(token);
        if(record.actor!=actor || record.index!=4u || record.previous!=1 || record.requested!=3)
            throw std::logic_error("death event state record mismatch");
        ++calls;
    });
    try {
        execution.ApplyDeathEvent(actor);
        if(monster.HealthState()!=3 || monster.ActorState().current[77]!=3u || calls!=1u)
            throw std::logic_error("death event did not update live Monster state");
        execution.ApplyDeathEvent(actor);
        if(calls!=1u)throw std::logic_error("unchanged death state emitted another event");
    } catch(...) {(void)router.Unsubscribe(subscription);throw;}
    if(!router.Unsubscribe(subscription))throw std::logic_error("death observer was not retired");
    // Drive an alternate on the live monster chain before repeating the
    // stock contract. The bridge below is scoped to this test only.
    {
        namespace rules=pal4::mods::rules;
        struct ResetDispatch {
            rules::Dispatcher saved=rules::dispatch;
            ~ResetDispatch(){rules::dispatch=saved;}
        } restore;
        static bool deny{};
        static unsigned callsToRule{};
        deny=false;
        callsToRule=0;
        rules::dispatch={
            [](std::string_view api) noexcept{return api=="pal4.rules.death";},
            [](std::string_view,std::string_view method,std::span<const rules::Input> in,
               std::span<const rules::Output> out) noexcept {
                if(method!="deathDecision" || in.size()!=4 || out.size()!=3 ||
                   in[0].value!=3 || in[1].value!=1 || in[2].value!=1 || in[3].value!=0)return false;
                ++callsToRule;
                out[0].value=deny?0:1;
                out[1].value=deny?0:5000;
                out[2].value=0;
                return true;
            }};
        (void)monster.SetHealthState(1u);
        monster.WriteResetStateRaw(5u,1u);
        execution.ApplyDeathEvent(actor);
        const auto cap=monster.Stat(0u);
        if(callsToRule!=1 || cap<=0 || monster.CurrentStat(7u)!=(cap<2?1:cap/2) ||
           monster.HealthState()==3 || execution.Property(actor).QueryStatus(5u)!=0u)
            throw std::logic_error("replacement failed to restore half HP");
        deny=true;
        (void)monster.SetHealthState(1u);
        monster.WriteResetStateRaw(5u,1u);
        execution.ApplyDeathEvent(actor);
        if(callsToRule!=2 || monster.HealthState()!=3)
            throw std::logic_error("replacement did not continue ordinary death");
    }
    // Exercise the real property event path with an armed one-shot revive.
    (void)monster.SetHealthState(1u);
    monster.WriteResetStateRaw(5u,1u);
    unsigned revives{};
    const auto revive=router.Subscribe(router.Key("ae_revive"),1,[&](std::uint32_t token){
        const auto payload=execution.ReadEventPayload(token);
        if(payload.size()!=1u || execution.Property(actor).QueryStatus(5u)!=0u ||
           monster.CurrentStat(7u)!=monster.Stat(0u))
            throw std::logic_error("revive payload, status or HP order incorrect");
        ++revives;
    });
    try {
        execution.ApplyDeathEvent(actor);
        if(revives!=1u || execution.Property(actor).QueryStatus(5u)!=0u ||
           monster.HealthState()==3 || monster.CurrentStat(7u)!=monster.Stat(0u))
            throw std::logic_error("armed death failed to revive exactly once");
        execution.ApplyDeathEvent(actor);
        if(revives!=1u || monster.HealthState()!=3)
            throw std::logic_error("consumed revive triggered again");
    } catch(...) {(void)router.Unsubscribe(revive);throw;}
    if(!router.Unsubscribe(revive))throw std::logic_error("revive observer was not retired");
}
}
