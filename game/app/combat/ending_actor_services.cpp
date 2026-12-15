#include "ending_actor_services.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_win_actions.h"

ChapterCombatEndingActorServices::ChapterCombatEndingActorServices(
    pal4::portable::CombatActorRegistry& actors, pal4::portable::CombatSkillExecution& skills,
    pal4::portable::CombatDeathStateReset& reset, pal4::portable::CombatWinActions& win) noexcept
    : actors_(actors), skills_(skills), reset_(reset), win_(win) {}

bool ChapterCombatEndingActorServices::IsNotStateThree(std::uint32_t actor) {
    (void)actors_.Player(actor);
    return skills_.Property(actor).Query268()!=3u;
}
void ChapterCombatEndingActorServices::ResetProperties(std::uint32_t actor) {
    (void)actors_.Player(actor);
    reset_.Reset(actor);
}
std::uint32_t ChapterCombatEndingActorServices::CreateWin(std::uint32_t actor) {
    (void)actors_.Player(actor);
    return win_.Create(actor);
}
void ChapterCombatEndingActorServices::CancelWin(std::uint32_t task) { win_.Discard(task); }
