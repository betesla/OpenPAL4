#include "core/combat/combat_cast_magic_effect.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/original_combat_data.h"
#include "core/objects/object_memory.h"
#include <array>
#include <bit>
#include <stdexcept>
#include <tuple>
#include <vector>
#include "magic_quote_checks.h"
using namespace pal4::portable;
int main(){
    OriginalCombatRecord row;row.fields.emplace("MA_MODEL",std::string("test"));row.fields.emplace("MA_TEXTURE",std::string{});
    for(unsigned i=1;i<=5;++i)row.fields.emplace("MONSTER_MAGIC_"+std::to_string(i),0u);
    OriginalCombatData data;data.monsters.emplace(1,row);CombatMonsterModel first(data,1,0),second(data,1,1);
    CombatActorRegistry actors;const auto source=actors.Register(first),target=actors.Register(second);
    std::vector<std::tuple<std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t>> calls;
    unsigned cast_notifications{},costs{};int delta{};
    CombatCastMagicServices services;
    services.notify_cast=[&](auto a,auto m,auto t){if(a!=source || m!=77u || t!=target)throw std::logic_error("cast operands");++cast_notifications;};
    services.change_stat=[&](auto a,auto field,auto amount){if(a!=source || field!=9u)throw std::logic_error("cast cost operands");++costs;delta=amount;return 12;};
    services.formula=[](auto index){if(index!=26u)throw std::logic_error("cast formula index");return 0.5f;};
    services.same_stage=[&](auto a){if(a!=target)throw std::logic_error("cast target stage");return std::vector<std::uint32_t>{target,source};};
    services.eligible=[](auto){return true;};services.allows_magic=[](auto){return true;};
    services.check_dodge=[](auto,auto,float)->bool{throw std::logic_error("same-side magic must not draw dodge");};
    services.actor_call=[&](auto a,auto slot,auto x,auto y){calls.emplace_back(a,slot,x,y);return 0;};
    CombatCastMagicEffect cast(actors,std::move(services));cast.Begin({77u,2u,900u,8u,3u,0.25f},source,target);
    ObjectMemory memory;const auto embedded=memory.Allocate(76u),record=memory.Allocate(152u);
    cast.BindEmbedded(embedded,record,memory);
    if(actors.BorrowCount(source)!=1u || actors.BorrowCount(target)!=1u || cast.Prepare()!=12 || delta!=-8 || costs!=1u || cast_notifications!=1u)
        throw std::logic_error("Magic prepare and leases");
    (void)cast.Impact(1);const std::vector<std::tuple<std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t>> expected{
        {target,488u,source,77u},{source,264u,900u,target},{target,260u,0u,target},{target,260u,9u,target},{target,396u,1u,0u},
        {source,488u,source,77u},{source,264u,900u,source},{source,260u,0u,source},{source,260u,9u,source}};
    if(calls!=expected || cast.Scale()!=0.5f)throw std::logic_error("Magic group impact ordering");
    if(memory.ReadDword(embedded+72u)!=std::bit_cast<std::uint32_t>(0.5f))throw std::logic_error("Magic group scale was not written to the real child");
    cast.Close();if(actors.BorrowCount(source) || actors.BorrowCount(target))throw std::logic_error("Magic cast leases leaked");
    calls.clear();
    cast.Begin({77u,2u,900u,8u,3u,0.25f},source,target);
    cast.BindEmbedded(embedded,record,memory);
    cast.ProcessQuick();
    if(calls!=expected || costs!=2u || cast_notifications!=2u || delta!=-8 ||
       memory.ReadDword(embedded+72u)!=std::bit_cast<std::uint32_t>(0.5f))
        throw std::logic_error("Quick Magic must charge once and dispatch the real group impact");
    bool rejected=false;try{cast.ProcessQuick();}catch(const std::logic_error&){rejected=true;}
    if(!rejected || costs!=2u || cast_notifications!=2u)throw std::logic_error("Quick Magic ran twice");
    cast.Close();
    if(actors.BorrowCount(source) || actors.BorrowCount(target))throw std::logic_error("Quick Magic cast leases leaked");
    calls.clear();
    cast.Begin({77u,2u,900u,8u,1u,0.25f},source,target);
    cast.BindEmbedded(embedded,record,memory);
    (void)cast.Prepare();(void)cast.Impact(1);
    const std::vector<std::tuple<std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t>> ally{
        {target,488u,source,77u},{source,264u,900u,target},{target,260u,0u,target},
        {target,260u,9u,target},{target,396u,1u,0u}};
    if(calls!=ally || cast.Scale()!=1.f || costs!=3u || cast_notifications!=3u || delta!=-8)
        throw std::logic_error("single ally Magic must charge once and dispatch the real skill");
    cast.Close();
    // Identity, target and Skill remain unchanged. The provider is already
    // detached: both real SetTarget paths must consume only the committed row.
    const auto quote=magic_quote_checks::exercise();
    for(bool quick:{false,true}){
        const auto before=costs;
        calls.clear();cast.Begin(quote,source,target);cast.BindEmbedded(embedded,record,memory);
        if(quick)cast.ProcessQuick();
        else{(void)cast.Prepare();(void)cast.Impact(1);}
        if(delta!=-4 || costs!=before+1 || cast_notifications!=costs || calls!=expected)
            throw std::logic_error("repriced Magic not charged once on group impact");
        cast.Close();
    }
    (void)memory.Free(record);(void)memory.Free(embedded);
    actors.Unregister(target);actors.Unregister(source);
}
