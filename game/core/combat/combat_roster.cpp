#include "core/combat/combat_roster.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_state_events.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
struct Guard {bool& busy;explicit Guard(bool& value):busy(value){if(busy)throw std::logic_error("Combat roster reentered");busy=true;}~Guard(){busy=false;}};
}
CombatRoster::CombatRoster(const OriginalCombatData& data,CombatActorRegistry& registry,CombatModelPool& pool)
    :data_(data),registry_(registry),model_pool_(&pool) {}
CombatRoster::CombatRoster(const OriginalCombatData& data,CombatActorRegistry& registry)
    :data_(data),registry_(registry) {}
CombatRoster::~CombatRoster(){
    if(model_pool_){
        for(const auto& monster:monsters_)try{monster->ModelBinding().Detach();}catch(...){}
        for(const auto& player:players_)try{player.model->Cache().Close();}catch(...){std::terminate();}
    }
    for(const auto& player:players_)if(registry_.Contains(player.actor)){
        if(player.stat_binding)player.stat_binding->UnbindActor(registry_,player.actor,*player.model);
        registry_.Unregister(player.actor);
    }
    for(const auto token:monster_tokens_)if(registry_.Contains(token))registry_.Unregister(token);
}
void CombatRoster::CreateMonsters(const ChapterCombatRequestConfig& config,std::uint32_t handle,std::int32_t count){
    CreateMonsters(config,handle,count,{});
}
void CombatRoster::CreateMonsters(const ChapterCombatRequestConfig& config,std::uint32_t handle,std::int32_t count,const std::function<void(std::uint32_t)>& on_created){
    Guard guard(busy_);
    if((stage_bound_ && !on_created) || !monsters_.empty())throw std::logic_error("Combat monster roster is not empty or is bound");
    config.CreateMonsters(handle,count,[&](std::int32_t id,std::uint32_t slot,std::int32_t state){
        AppendMonster(id, slot, state, on_created);
    });
}
void CombatRoster::CreateSummonedMonster(std::int32_t id, const std::function<void(std::uint32_t)>& on_created) {
    Guard guard(busy_);
    if(!stage_bound_ || !on_created)throw std::logic_error("Combat summon requires a bound stage");
    AppendMonster(id, 6u, 0, on_created);
}
void CombatRoster::AppendMonster(std::int32_t id, std::uint32_t slot, std::int32_t state,
                                const std::function<void(std::uint32_t)>& on_created) {
    if(!data_.monsters.contains(id))return; // Original 5334A0 ignores missing records.
    if(state==1)throw std::logic_error("Combat monster abnormal state requires skill 17020");
    auto monster=std::make_unique<CombatMonsterModel>(data_,id,slot);
    monsters_.reserve(monsters_.size()+1);monster_tokens_.reserve(monster_tokens_.size()+1);
    const auto token=registry_.Register(*monster);
    try{if(model_pool_)monster->BindModel(registry_,token,*model_pool_);}catch(...){registry_.Unregister(token);throw;}
    monsters_.push_back(std::move(monster));monster_tokens_.push_back(token);
    if(on_created)on_created(token);
}
void CombatRoster::CreatePlayers(const PlayerRoster& roster,std::span<const EquipmentInstance> inventory,
                                 const std::array<PlayerBinding,4>& bindings){
    CreatePlayers(roster,inventory,bindings,{},{});
}
void CombatRoster::CreatePlayers(const PlayerRoster& roster,std::span<const EquipmentInstance> inventory,
                                 const std::array<PlayerBinding,4>& bindings,
                                 const std::function<void(std::uint32_t)>& prepare_source,
                                 const std::function<void(std::uint32_t)>& on_created){
    Guard guard(busy_);
    if((stage_bound_ && !on_created) || !players_.empty() || !roster.Prepared())throw std::logic_error("Combat Player roster is unavailable");
    std::vector<std::size_t> order;
    for(std::size_t i=0;i<roster.Slots().size();++i)if(roster.Slots()[i].inventory_enabled)order.push_back(i);
    std::sort(order.begin(),order.end(),[&](auto a,auto b){
        return std::bit_cast<std::int32_t>(roster.Slots()[a].script_index)<
               std::bit_cast<std::int32_t>(roster.Slots()[b].script_index);
    });
    const auto position=order.size()==1?1u:6u;
    for(const auto index:order){
        if(prepare_source)prepare_source(static_cast<std::uint32_t>(index));
        const auto& binding=bindings[index];
        const auto& source=roster.Slots()[index];
        const auto& model=binding.requested_model.empty()?source.combat_source.Role().texts[2]:binding.requested_model;
        if(!binding.events || (model_pool_ && !binding.activation) || model.empty())
            throw std::logic_error("Combat Player model or stat event owner is unbound");
        auto player=std::make_unique<CombatPlayerModel>(source,inventory,model,*binding.events);
        players_.reserve(players_.size()+1);
        const auto token=registry_.Register(*player);
        auto* stat_binding=dynamic_cast<ICombatPlayerStatBinding*>(binding.events);
        try{
            if(stat_binding)stat_binding->BindActor(registry_,token,*player);
            try{if(model_pool_)player->BindCache(registry_,token,*model_pool_,*binding.activation);}
            catch(...){if(stat_binding)stat_binding->UnbindActor(registry_,token,*player);throw;}
        }catch(...){registry_.Unregister(token);throw;}
        const auto initial=on_created && position==6u?roster.Slots()[index].script_index:position;
        players_.push_back({static_cast<std::uint32_t>(index),initial,token,std::move(player),stat_binding});
        if(on_created)on_created(token);
    }
}
void CombatRoster::SetPlayerPosition(std::uint32_t actor,std::uint32_t position){
    if(position>=3u)throw std::out_of_range("invalid Combat Player stage position");
    const auto found=std::find_if(players_.begin(),players_.end(),[actor](const auto& value){return value.actor==actor;});
    if(found==players_.end())throw std::out_of_range("unknown Combat Player");found->position=position;
}
void CombatRoster::MarkPlayerReserve(std::uint32_t actor){
    const auto found=std::find_if(players_.begin(),players_.end(),[actor](const auto& value){return value.actor==actor;});
    if(found==players_.end())throw std::out_of_range("unknown Combat Player");
    found->position=6u;
}
bool CombatRoster::HasPlayers() const noexcept{return !players_.empty();}
const std::vector<std::unique_ptr<CombatMonsterModel>>& CombatRoster::Monsters() const noexcept{return monsters_;}
const std::vector<CombatRoster::PlayerEntry>& CombatRoster::Players() const noexcept{return players_;}
std::uint32_t CombatRoster::MonsterActor(std::size_t index) const{return monster_tokens_.at(index);}
void CombatRoster::Clear(){
    Guard guard(busy_);
    if(stage_bound_)throw std::logic_error("Combat stage must unbind before roster clear");
    for(const auto& monster:monsters_)if(!monster->Skills().Empty())
        throw std::logic_error("Combat monster skills must be cleaned before roster clear");
    for(const auto& player:players_){
        const auto state=player.model->ActorState();
        if(!state.timed.empty() || !state.permanent.empty())
            throw std::logic_error("Combat Player skills must be cleaned before roster clear");
    }
    for(const auto& player:players_)if(!registry_.Contains(player.actor))
        throw std::logic_error("Combat Player registry binding was removed");
    for(const auto token:monster_tokens_)if(!registry_.Contains(token))
        throw std::logic_error("Combat monster registry binding was removed");
    for(const auto& player:players_)if(registry_.BorrowCount(player.actor)!=(model_pool_ && player.model->Cache().OwnsLease()?1u:0u))
        throw std::logic_error("Combat Player has other active owners");
    for(std::size_t i=0;i<monsters_.size();++i){
        const auto own=model_pool_ && monsters_[i]->ModelBinding().OwnsChild()?1u:0u;
        if(registry_.BorrowCount(monster_tokens_[i])!=own)
            throw std::logic_error("Combat monster has other active owners");
    }
    if(model_pool_){
        for(const auto& monster:monsters_)monster->ModelBinding().Detach();
        for(const auto& player:players_)player.model->Cache().Close();
    }
    for(const auto& player:players_)if(registry_.BorrowCount(player.actor))
        throw std::logic_error("Combat Player acquired an owner during cleanup");
    for(const auto token:monster_tokens_)if(registry_.BorrowCount(token))
        throw std::logic_error("Combat monster acquired an owner during cleanup");
    for(const auto& player:players_){
        if(player.stat_binding)player.stat_binding->UnbindActor(registry_,player.actor,*player.model);
        registry_.Unregister(player.actor);
    }
    for(const auto token:monster_tokens_)registry_.Unregister(token);
    players_.clear();monsters_.clear();monster_tokens_.clear();
}
}
