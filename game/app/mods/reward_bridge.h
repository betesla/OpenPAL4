#pragma once
#include "core/mods/battle_framework.h"
#include "core/mods/reward_port.h"
namespace pal4::mods {
using ManagedAward=std::function<void(int,int,const std::vector<BattleUnit>&)>;
inline thread_local ManagedAward* managedAward{};
inline void ManagedReward(int rating,int turns,const std::vector<BattleUnit>& units){
    if(managedAward)(*managedAward)(rating,turns,units);
}
}
