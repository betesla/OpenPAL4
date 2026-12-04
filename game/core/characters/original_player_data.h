#pragma once
#include "core/resources/original_database.h"
#include "core/characters/player_equipment.h"

namespace pal4::portable {
struct OriginalPlayerData {
    RoleCatalog roles;
    std::vector<UpgradeRecord> upgrades;
    EquipmentCatalog equipment;
};
OriginalPlayerData ReadOriginalPlayerData(const OriginalDatabaseCatalogs& database);
}
