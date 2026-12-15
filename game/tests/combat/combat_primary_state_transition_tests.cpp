#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>

namespace pal4::portable {
// Uses a dedicated registered original-data Monster with an empty skill list.
void TestCombatPrimaryStateTransition(CombatActorRegistry& registry,std::uint32_t actor,
    CombatSkillExecution& skills,CombatSkillSystemOwner& system,
    CombatMonsterStateEvents& events,pal4::NativeScriptEventRouter& router,
    const OriginalCombatData& data){
    auto& monster=registry.Monster(actor);auto& chain=skills.Property(actor);
    if(!monster.Skills().Empty() || chain.PropertyCount()!=9 || chain.Query244()!=0)
        throw std::invalid_argument("primary transition requires a clean actor fixture");
    monster.WritePrimaryMotionRaw(4u);(void)chain.CreateStatus(1u,4u);
    CombatPrimaryStateTransition transition(registry,skills,system,events);
    unsigned seen{};
    const auto subscription=router.Subscribe(router.Key("me_state_changed"),2,[&](std::uint32_t token){
        if(!router.CurrentTypedPayloadOwner())return;
        const auto& record=events.Record(token);
        if(record.actor!=actor || record.index!=1u || record.previous!=4 || record.requested!=0)
            throw std::runtime_error("primary state event payload mismatch");
        ++seen;
    });
    struct Unsubscribe {pal4::NativeScriptEventRouter& router;std::uint32_t token;~Unsubscribe(){(void)router.Unsubscribe(token);}} unsubscribe{router,subscription};
    if(transition.SetPrimaryMotionState(actor,0u)!=0u || chain.Query244()!=0u ||
       chain.PropertyCount()!=9 || seen!=1u)
        throw std::runtime_error("primary state transition did not clear status and emit event");
}
}
