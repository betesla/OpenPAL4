#pragma once

#include "core/saves/game_data_save.h"
#include "core/characters/player_manager_save.h"
#include "core/inventory/inventory.h"
#include "core/inventory/equipment_inventory.h"
#include <filesystem>

namespace pal4::portable {
// A fully decoded original archive. No live game owner is changed while
// validating a slot; trailing subsystem payloads remain typed, not disk caches.
struct GameSaveSnapshot {
    std::string marker;
    GameSaveHeader header;
    GameDataSaveState game_data;
    InventorySaveState inventory;
    EquipmentInventorySaveState equipment;
    GameSaveAfterInventoryState after_inventory;
};
GameSaveSnapshot ReadGameSaveSnapshot(const std::filesystem::path& game_root,
    std::int32_t slot, const PropertyCatalog&, const EquipmentCatalog&);
}
