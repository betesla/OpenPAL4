#pragma once

#include "core/saves/native_game_save_archive_buffer.h"
#include "core/saves/native_game_save_archive_reader.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"

namespace pal4::portable {

// Appends/consumes exactly one original IY_SERIALIZE_FLAG section at the
// caller's existing archive cursor. The section is staged before owner restore.
void WriteInventorySaveSection(NativeGameSaveArchiveBuffer& output,
                               const Inventory& inventory,
                               const EquipmentInventory& equipment);
void ReadInventorySaveSection(NativeGameSaveArchiveReader& input,
                              Inventory& inventory,
                              EquipmentInventory& equipment);

} // namespace pal4::portable
