#pragma once
#include "core/characters/player_equipment.h"

namespace pal4::portable {
class CombatSkillSystemOwner;
// The supplied SkillSystem must be the live original singleton, already
// constructed, with the chapter's shared MT. It must outlive the binding.
PlayerEquipment::SceneRefresh MakeScenePlayerEquipmentRefresh(CombatSkillSystemOwner&);
class ScenePlayerSkillCollection;
void RefreshStagedScenePlayer(PlayerActorState&,std::uint32_t token,
    const std::array<std::uint32_t,6>&,std::span<const EquipmentInstance>,ScenePlayerSkillCollection*);
void SyncScenePlayerProgress(const PlayerActorState&,PlayerProgress&);
}
