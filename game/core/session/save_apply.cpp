#include "core/session/save_apply.h"

#include "core/session/game_data_state.h"
#include "core/inventory/inventory.h"
#include "core/characters/player_equipment.h"
#include "core/characters/player_manager_equipment_restore.h"
#include "core/scene/arena_source.h"
#include "core/effects/atomic_distance.h"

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
    if (snapshot.game_data.entries[69] != 0 && !host.pet_owner)
        throw std::logic_error("enabled pet restore requires its persistent owner");
    GameDataStateOwners game_data{
        host.game_entries, host.game_globals, host.game_clock, *host.tutorial,
        host.settings, host.pet_show};
    RestoreGameDataState(snapshot.game_data, game_data);
    // The new arena and player bindings are not installed yet.
    if (host.pet_owner) host.pet_owner->SetEnabled(host.pet_show != 0u);

}
void ApplyChapterSaveInventory(ChapterHost& host,const GameSaveSnapshot& snapshot) {
    RequireOwners(host);
    // The original PlayerManager ERES step resolves saved equipment sequence
    // numbers against the Inventory section, so preserve this section order.
    host.inventory->RestoreSaveState(snapshot.inventory);
    host.player_equipment->Stock().RestoreSaveState(snapshot.equipment);
    // Retain every opaque layer, even with no extensions installed. Never
    // apply extension transactions to inventory, gold or player save owners.
    host.save_layers=snapshot.save_layers;
}
PlayerManagerMetadataSaveState ApplyChapterSavePlayers(ChapterHost& host,const GameSaveSnapshot& snapshot) {
    RequireOwners(host);
    RestorePlayerManagerEquipmentState(snapshot.after_inventory.player_manager,
                                       host.players, *host.player_equipment);

    // The serialized Player role text (not the header's first-player icon
    // flag) carries the actual model for each slot, including mixed garbs.
    for(std::uint32_t index=0;index<host.players.Slots().size();++index){
        const auto& slot=host.players.Slots()[index];
        const auto model=slot.combat_source.Role().texts[2];
        if(model==slot.role.Text("RA_MODEL"))continue;
        if(!host.arena_source || !host.distance || host.players.Resource(index) ||
           model.empty() || model.find_first_not_of("0123456789")!=model.npos)
            throw std::logic_error("saved costume requires original assets and a cold player owner");
        auto actor=std::make_unique<Actor>(host.arena_source->ReadOriginalActorResource(
            "gamedata\\PALActor\\"+model+"\\",model,{},true));
        PrepareActorInstanceRoot(*actor);
        auto distance=std::make_unique<AtomicDistanceInstance>(*actor,*host.distance);
        host.player_distance[index].reset();
        host.players.ReplaceDetachedModel(index,model,std::move(actor));
        host.player_distance[index]=std::move(distance);
    }

    // Camera/world placement and PlayerManager Valid words belong to owners
    // installed by the subsequent scene/navigation restore. Keep them typed.
    return snapshot.after_inventory.player_manager.metadata;
}

}  // namespace pal4::portable
