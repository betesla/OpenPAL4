#include "core/session/save_apply.h"

#include "core/session/game_data_state.h"
#include "core/inventory/inventory.h"
#include "core/characters/player_equipment.h"
#include "core/characters/player_manager_equipment_restore.h"

#include <stdexcept>

namespace pal4::portable {

namespace {
void RequireOwners(ChapterHost& host) {
    if (!host.game || host.game->Depth() != 0u || !host.tutorial ||
        !host.inventory || !host.player_equipment ||
        !host.players.Prepared() || host.players.GraphicsSuspended() ||
        !host.player_equipment->OwnsRoster(host.players))
        throw std::logic_error(
            "save restore requires a cold script stack and prepared live owners");

}
}
void ApplyChapterSaveGameData(ChapterHost& host,const GameSaveSnapshot& snapshot) {
    RequireOwners(host);
    if (snapshot.game_data.entries[69] != 0 ||
        (host.pet_owner && host.pet_owner->Enabled()))
        throw std::logic_error("save restore of an enabled pet requires its scene and actor owners");
    GameDataStateOwners game_data{
        host.game_entries, host.game_globals, host.game_clock, *host.tutorial,
        host.settings, host.pet_show};
    RestoreGameDataState(snapshot.game_data, game_data);

}
void ApplyChapterSaveInventory(ChapterHost& host,const GameSaveSnapshot& snapshot) {
    RequireOwners(host);
    // The original PlayerManager ERES step resolves saved equipment sequence
    // numbers against the Inventory section, so preserve this section order.
    host.inventory->RestoreSaveState(snapshot.inventory);
    host.player_equipment->Stock().RestoreSaveState(snapshot.equipment);
}
PlayerManagerMetadataSaveState ApplyChapterSavePlayers(ChapterHost& host,const GameSaveSnapshot& snapshot) {
    RequireOwners(host);
    RestorePlayerManagerEquipmentState(snapshot.after_inventory.player_manager,
                                       host.players, *host.player_equipment);

    // Camera/world placement and PlayerManager Valid words belong to owners
    // installed by the subsequent scene/navigation restore. Keep them typed.
    return snapshot.after_inventory.player_manager.metadata;
}

}  // namespace pal4::portable
