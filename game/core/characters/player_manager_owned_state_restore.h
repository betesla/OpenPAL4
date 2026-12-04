#pragma once

#include "core/characters/player_manager_save.h"

namespace pal4::portable {

// Restores serialized Role fields, HostServer-backed collections, forbidden
// skills and InTeam into their existing PlayerRoster/ScenePlayerCombatSource
// owners. Inventory records must already be restored by the earlier section.
void RestorePlayerManagerOwnedState(const PlayerManagerSaveState& state,
                                   PlayerRoster& players);

// Native GameConfigLoader applies Role and InTeam before ERES fields.
void RestorePlayerManagerRoleState(const PlayerManagerSaveState& state,
                                   PlayerRoster& players);

// Native loader applies HostServer and ForbidenSkill after the final HP/MP
// setter calls and before collection processing.
void RestorePlayerManagerCollections(const PlayerManagerSaveState& state,
                                     PlayerRoster& players);

}  // namespace pal4::portable
