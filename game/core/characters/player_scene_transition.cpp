#include "core/characters/player.h"
#include "core/session/interaction.h"
#include "core/scene/game_arena_player_selection.h"
#include <stdexcept>
namespace pal4::portable {
void PlayerRoster::PrepareSceneTransition(std::string_view world,std::string_view scene,std::uint32_t type,
    const std::function<void(bool)>& control,const std::function<void(std::uint32_t)>& bind,
    const std::function<void(std::uint32_t,std::string_view)>& action){
    RequireGraphicsRunning();
    if(!prepared_||world.empty()||scene.empty()||!control)throw std::logic_error("player loading scene/context is unavailable");
    for(bool entered:resource_entered_)if(entered)throw std::logic_error("prior player scene cameras must retire before destination selection");
    if(type!=2&&slots_[0].inventory_enabled&&leader_!=0&&(!bind||!action))throw std::logic_error("loading leader conversion requires real bind/action consumers");
    // Destination context is borrowed by the actual OnAdd callback. The old
    // leader's slot keeps its old membership until the original OnRemove step.
    world_=world;scene_=scene;
    struct Runtime final:IGameArenaPlayerSelection {
        PlayerRoster& players;const std::function<void(bool)>& control;
        const std::function<void(std::uint32_t)>& bind;
        const std::function<void(std::uint32_t,std::string_view)>& action;
        Runtime(PlayerRoster& p,const std::function<void(bool)>& c,const std::function<void(std::uint32_t)>& b,const std::function<void(std::uint32_t,std::string_view)>& a):players(p),control(c),bind(b),action(a){}
        void SetControllerSceneMode(bool enabled)override{control(enabled);}
        bool PlayerZeroHasData()override{return players.Slots()[0].inventory_enabled;}
        void ConvertLeaderZero()override{players.SetLeader(0,bind,action);}
    } runtime(*this,control,bind,action);
    if(type!=2u && interaction::allow(world,&interaction::Rules::carry) && slots_[leader_].inventory_enabled)
        runtime.SetControllerSceneMode(type!=1u);
    else GameArenaPlayerSelection::Apply(type,runtime);
}
}
