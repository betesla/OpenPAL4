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
    std::int32_t matching_skill{};
    for(const auto& [id,skill]:data.skills){
        const auto* value=skill.Find("MUTEX_ID");
        if(value && std::holds_alternative<std::uint32_t>(*value) && std::get<std::uint32_t>(*value)==40u){matching_skill=id;break;}
    }
    if(!matching_skill)throw std::runtime_error("original mutex40 skill is absent");
    monster.Skills().Adopt({matching_skill,actor,false,0u});
    CombatPrimaryStateTransition transition(registry,skills,system,events);
    bool rejected=false;
    try{(void)transition.SetPrimaryMotionState(actor,0u);}catch(const std::logic_error&){rejected=true;}
    if(!rejected || chain.Query244()!=4u || chain.PropertyCount()!=1 || monster.Skills().Timed().size()!=1)
        throw std::runtime_error("unbound conditional cleanup mutated state");
    skills.CleanupActorSkills(actor);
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
