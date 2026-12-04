#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_skill_execution.h"
#include "core/scripting/native_script_event_router.h"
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
}
}
