#pragma once
#include "core/combat/magic_window_skill_catalog.h"
#include "core/scene/scene_player_combat_source.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace pal4::portable {
// A read-only planning pass. Spending is not equivalent to a character's whole
// base element: another mounted rule may grant unbilled points or free spells.
struct MagicRefundPlan {
    std::array<std::uint32_t,5> paid{};
    std::array<std::set<std::uint32_t>,5> revoke;
    bool prepare(unsigned schools,std::int32_t allowance,const PlayerActorState& state,
                 const PlayerCollections& lists,std::span<const MagicDbSkillRecord> catalog){
        if(!schools || (schools&~31u) || allowance<0 || catalog.empty())return false;
        std::map<unsigned,const MagicDbSkillRecord*> byKey;
        for(const auto& r:catalog)if(!byKey.emplace(r.key,&r).second)return false;
        MagicRefundPlan next;
        std::uint64_t spent=0;
        for(unsigned i=0;i<5;++i){
            const auto& debits=lists.properties[i];
            const auto& skills=lists.indexed[i];
            if(debits.size()>1024 || skills.size()>1024)return false;
            const bool selected=(schools&(1u<<i))!=0;
            std::set<unsigned> learned,billed;
            if(selected){
                for(auto id:skills)if(!learned.insert(id).second)return false;
            }
            for(const auto& [id,amount]:debits){
                if(!billed.insert(id).second)return false;
                spent+=amount;
                if(spent>static_cast<std::uint64_t>(allowance))return false;
                if(!selected || !amount)continue;
                const auto found=byKey.find(id);
                if(!id || found==byKey.end() || found->second->category!=i ||
                   found->second->threshold_3c!=amount || !learned.contains(id) ||
                   !next.revoke[i].insert(id).second)return false;
                next.paid[i]+=amount;
            }
            if(!next.paid[i])continue;
            const auto base=state.base[31+i],effective=state.current[31+i];
            if(base>0x7fffffffu || effective>0x7fffffffu || base<next.paid[i] || effective<next.paid[i])return false;
        }
        *this=std::move(next);
        return true;
    }
    void apply(PlayerActorState& state,PlayerCollections& lists)const{
        for(unsigned i=0;i<5;++i)if(paid[i]){
            state.base[31+i]-=paid[i];state.current[31+i]-=paid[i];
            std::erase_if(lists.properties[i],[&](const auto& row){return revoke[i].contains(row[0]);});
            std::erase_if(lists.indexed[i],[&](auto id){return revoke[i].contains(id);});
        }
    }
};
} // namespace pal4::portable
