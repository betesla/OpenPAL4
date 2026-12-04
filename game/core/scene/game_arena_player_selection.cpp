#include "core/scene/game_arena_player_selection.h"
namespace pal4 {
void GameArenaPlayerSelection::Apply(std::optional<std::uint32_t> type,IGameArenaPlayerSelection& runtime){
    if(!type)return;
    runtime.SetControllerSceneMode(*type!=1);
    if(*type!=2&&runtime.PlayerZeroHasData())runtime.ConvertLeaderZero();
}
}
