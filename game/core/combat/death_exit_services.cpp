#include "core/combat/death_exit_services.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
ChapterCombatDeathExitServices::ChapterCombatDeathExitServices(CombatStartOwner& start,
    CombatSkillExecution& skills,ChapterCombatRosterRetirement& retirement,
    pal4::NativeDialogSettingsSnapshot& settings)
    :start_(start),skills_(skills),retirement_(retirement),settings_(settings) {}
std::int32_t ChapterCombatDeathExitServices::Slot(std::uint32_t actor) {
    auto& registry=start_.Registry();
    return registry.Kind(actor)==CombatActorKind::player
        ? std::bit_cast<std::int32_t>(registry.Player(actor).RoleData().words[4])
        : std::bit_cast<std::int32_t>(registry.Monster(actor).Slot());
}
std::int32_t ChapterCombatDeathExitServices::ProgressEnabled(std::uint32_t actor) {
    auto& monster=start_.Registry().Monster(actor);
    const auto* value=monster.BaseProperties().Find("COUNT");
    if(!value || !std::holds_alternative<std::uint32_t>(*value))
        throw std::logic_error("Combat Monster COUNT field missing");
    return std::bit_cast<std::int32_t>(std::get<std::uint32_t>(*value));
}
bool ChapterCombatDeathExitServices::HasReviveStatus(std::uint32_t actor) {
    return skills_.Property(actor).QueryStatus(5u)==1u;
}
void ChapterCombatDeathExitServices::Retire(std::uint32_t actor) { retirement_.ReleaseActor(actor); }
void ChapterCombatDeathExitServices::InitializeReplacement(std::uint32_t actor,std::int32_t slot) {
    if(slot<0)throw std::out_of_range("Combat replacement slot");
    start_.InitializeReplacement(actor,static_cast<std::uint32_t>(slot));
}
void ChapterCombatDeathExitServices::RecordMonsterProgress(std::uint32_t id) { settings_.RecordMonsterProgress(std::bit_cast<std::int32_t>(id)); }
}
