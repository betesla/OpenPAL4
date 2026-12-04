#include "core/saves/game_save_snapshot.h"
#include "core/inventory/inventory_save.h"
#include <stdexcept>

namespace pal4::portable {
GameSaveSnapshot ReadGameSaveSnapshot(const std::filesystem::path& game_root,
    std::int32_t slot, const PropertyCatalog& properties,
    const EquipmentCatalog& equipment_catalog) {
    if(slot<0 || slot>=100)throw std::out_of_range("save slot outside menu range");
    NativeGameSaveArchiveReader archive;
    if(!archive.OpenSlot(game_root,slot))throw std::runtime_error(archive.LastError());
    GameSaveSnapshot result;
    const auto marker=archive.ReadMarker();
    if(!marker || !archive.ReadHeader(result.header))
        throw std::runtime_error("truncated game save header: "+archive.LastError());
    result.marker=*marker;
    result.game_data=ReadGameDataSaveSection(archive);
    Inventory inventory(properties);
    EquipmentInventory equipment(equipment_catalog);
    ReadInventorySaveSection(archive,inventory,equipment);
    result.inventory=inventory.CaptureSaveState();
    result.equipment=equipment.CaptureSaveState();
    result.after_inventory=ReadGameSaveAfterInventory(archive);
    return result;
}
}
