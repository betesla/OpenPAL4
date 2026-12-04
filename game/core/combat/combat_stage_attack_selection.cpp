#include "core/combat/combat_stage_attack_selection.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_stage_entry.h"
#include <stdexcept>
#include <variant>
namespace pal4::portable {
CombatStageAttackSelection::CombatStageAttackSelection(CombatActorRegistry& actors,CombatStageEntry& stage)
    :actors_(actors),stage_(stage){}
std::uint32_t CombatStageAttackSelection::AttackMode(std::uint32_t actor){
    if(actors_.Kind(actor)==CombatActorKind::player)return actors_.Player(actor).RoleData().words[6];
    const auto* field=actors_.Monster(actor).BaseProperties().Find("PHYSICAL_ATK_TARGETT");
    if(!field || !std::holds_alternative<std::uint32_t>(*field))throw std::logic_error("Combat attack target mode absent");
    return std::get<std::uint32_t>(*field);
}
std::optional<std::uint32_t> CombatStageAttackSelection::FirstOpposingActor(std::uint32_t actor){
    const auto& candidates=actors_.Kind(actor)==CombatActorKind::player?stage_.Stage():stage_.PlayerStage();
    if(candidates.empty())return {};
    const auto candidate=candidates.front();
    if(!actors_.Contains(candidate))throw std::logic_error("Combat opposing stage contains a retired actor");
    return candidate;
}
}
