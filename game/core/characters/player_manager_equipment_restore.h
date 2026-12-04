#pragma once

#include "core/characters/player_equipment.h"
#include "core/characters/player_manager_save.h"

namespace pal4::portable {

// Inventory must already be restored into equipment.Stock(). ERES uses the
// shared atoi parser, then the final saved HP/MP setters run in native order.
void RestorePlayerManagerEquipmentState(
    const PlayerManagerSaveState& state, PlayerRoster& players,
    PlayerEquipment& equipment);

}  // namespace pal4::portable
