#pragma once
#include "core/saves/game_data_save.h"
#include "core/scripting/script.h"
namespace pal4::portable {
class GameDataEntries;class GameClock;class TutorialServices;struct Settings;
struct GameDataStateOwners {
    GameDataEntries& entries;
    ScriptGlobals& globals;
    GameClock& clock;
    TutorialServices& tutorial;
    Settings& settings;
    std::uint32_t& pet_show;
};
// SaveSlot (5CBEA0) first synchronizes globals/pet into GameData; its serializer
// then updates entry70 from the portrait countdown owner (4BFA40), not GameClock.
GameDataSaveState CaptureGameDataState(GameDataStateOwners owners,std::uint32_t portrait_timer_duration);
// This restores GameData owners only. The full loader must retire old script/UI
// owners and restore the remaining sections before resuming any game execution.
void RestoreGameDataState(const GameDataSaveState& state,GameDataStateOwners owners);
} // namespace pal4::portable
