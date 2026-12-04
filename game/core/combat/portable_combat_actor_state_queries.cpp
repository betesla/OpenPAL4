#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/characters/actor_manager_property_state.h"

namespace pal4::portable {
std::uint32_t CombatActorStateQueries::PrimaryState(std::uint32_t actor) const {
    return skills_.Property(actor).Query244();
}
std::uint32_t CombatActorStateQueries::CombatMode(std::uint32_t actor) const {
    return skills_.Property(actor).Query252();
}
std::uint32_t CombatActorStateQueries::SecondaryState(std::uint32_t actor) const {
    return skills_.Property(actor).Query268();
}
std::uint32_t CombatActorStateQueries::ActionState(std::uint32_t actor) const {
    return skills_.Property(actor).QueryActionState();
}
double CombatActorStateQueries::AttackFactor(std::uint32_t actor,std::uint32_t index) const {
    return skills_.Property(actor).QueryAttackFactor(index);
}
bool CombatActorStateQueries::IsUnavailable(std::uint32_t actor) const {
    return ActorManagerPropertyState::IsUnavailableState(skills_.FacetState(actor));
}
}
