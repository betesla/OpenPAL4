#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/scene/arena_source.h"
#include <iostream>

namespace pal4::portable {
void TestCombatShadowInventory(CombatStartOwner& start,ArenaSource& source){
    const auto show=[&](std::uint32_t id,const CombatBoundModelView& view){
        const auto model=view.playback.ModelName();
        const auto directory="gamedata\\PALActor\\"+std::string(model)+"\\";
        const bool present=bool(source.ReadObjectMember(directory,std::string(model)+"_shadow.dff"));
        std::cout<<"Combat original shadow actor="<<id<<" model="<<model<<" present="<<present<<'\n';
    };
    for(const auto& player:start.Roster().Players())if(player.model->Cache().Active())show(player.actor,player.model->Cache().Current());
    for(std::size_t i=0;i<start.Roster().Monsters().size();++i){
        const auto id=start.Roster().MonsterActor(i);auto& binding=start.Registry().Monster(id).ModelBinding();
        if(binding.Attached())show(id,binding.View());
    }
}
}
