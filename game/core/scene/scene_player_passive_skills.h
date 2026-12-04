#pragma once
#include "core/scene/scene_player_combat_source.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace pal4::portable {
class CombatSkillSystemOwner;
struct EquipmentInstance;
struct OriginalCombatData;
// 43F7E0 collection order: equipment slots, five Magic arrays, then Stunts.
std::vector<std::int32_t> CollectScenePlayerPassiveSkills(
    const OriginalCombatData&,const CombatSkillSystemOwner&,
    const std::array<std::uint32_t,6>& equipment,std::span<const EquipmentInstance>,
    const PlayerCollections&);
}
