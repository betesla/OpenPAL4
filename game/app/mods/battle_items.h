#pragma once
#include "core/mods/party.h"
#include "core/mods/battle_framework.h"
#include <algorithm>
#include <ostream>
#include <sstream>

namespace pal4::mods {
// Called against a copy of the live roster, *after* the owning session
// captures its rollback checkpoint. Never charge an absent or full target.
inline void ApplyBattleItems(std::vector<BattleUnit>& units,std::ostream& log){
    const auto doses=ActiveParty().prepared();
    if(doses.empty())return;
    auto next=ActiveParty();
    auto candidate=units;
    std::ostringstream events;
    bool changed=false;
    for(const auto& item:doses){
        const auto found=std::find_if(candidate.begin(),candidate.end(),[&](const auto& row){
            return !row.enemy && row.id==item.target;
        });
        if(found==candidate.end() || found->hp<=0)continue;
        auto& u=*found;
        auto add=[](int before,int amount,int cap){
            return static_cast<int>(std::min<std::int64_t>(std::int64_t(before)+amount,cap));
        };
        const int hp=add(u.hp,item.hp,u.max_hp),mp=add(u.mp,item.mp,u.max_mp);
        const int attack=item.boost.project(3,u.attack),defense=item.boost.project(4,u.defense),
                  speed=item.boost.project(5,u.speed);
        if(hp==u.hp && mp==u.mp && attack==u.attack && defense==u.defense && speed==u.speed)continue;
        next.consumeBattle(item);
        events<<"party item consumed owner="<<item.owner<<" sku="<<item.sku<<" target="<<u.id
              <<" hp="<<u.hp<<"->"<<hp<<" mp="<<u.mp<<"->"<<mp
              <<" attack="<<u.attack<<"->"<<attack<<" defense="<<u.defense<<"->"<<defense
              <<" speed="<<u.speed<<"->"<<speed<<'\n';
        u.hp=hp;u.mp=mp;u.attack=attack;u.defense=defense;u.speed=speed;
        changed=true;
    }
    if(!changed)return;
    log<<events.str();
    ActiveParty()=std::move(next);
    units=std::move(candidate);
}
} // namespace pal4::mods
