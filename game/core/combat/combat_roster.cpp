#include "core/combat/combat_roster.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/guest_source.h"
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
void CombatRoster::CreateMonsters(const ChapterCombatRequestConfig& config,std::uint32_t handle,std::int32_t count,const std::function<void(std::uint32_t,std::int32_t)>& on_created){
    Guard guard(busy_);
    if((stage_bound_ && !on_created) || !monsters_.empty())throw std::logic_error("Combat monster roster is not empty or is bound");
    config.CreateMonsters(handle,count,[&](std::int32_t id,std::uint32_t slot,std::int32_t state){
        if(state==1 && !on_created && data_.monsters.contains(id))
            throw std::logic_error("Combat entry skill requires actor-start services");
        const auto actor=AppendMonster(id,slot);
        if(actor && on_created)on_created(actor,state);
    });
}
void CombatRoster::CreateSummonedMonster(std::int32_t id, const std::function<void(std::uint32_t)>& on_created) {
    Guard guard(busy_);
    if(!stage_bound_ || !on_created)throw std::logic_error("Combat summon requires a bound stage");
    if(const auto actor=AppendMonster(id,6u))on_created(actor);
}
std::uint32_t CombatRoster::AppendMonster(std::int32_t id, std::uint32_t slot) {
    if(!data_.monsters.contains(id))return 0u; // Original 5334A0 ignores missing records.
    auto monster=std::make_unique<CombatMonsterModel>(data_,id,slot);
    monsters_.reserve(monsters_.size()+1);monster_tokens_.reserve(monster_tokens_.size()+1);
    const auto token=registry_.Register(*monster);
    try{if(model_pool_)monster->BindModel(registry_,token,*model_pool_);}catch(...){registry_.Unregister(token);throw;}
    monsters_.push_back(std::move(monster));monster_tokens_.push_back(token);
    return token;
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
    const auto& rules=roster.BattleLineup();
    rules.Validate();
    limit_=static_cast<std::uint8_t>(rules.limit);
    managed_=false;
    temporary_=rules.Temporary();
    enemy_hud_=rules.enemy_hud;
    std::vector<std::size_t> order;
    if(temporary_) {
        for(auto id:rules.temporary_roles) {
            const auto index=id-1001u;
            const auto& source=roster.Slots().at(index);
            if(source.role.Number("ROLE_ID")!=id || !source.combat_source.Ready())
                throw std::logic_error("temporary Combat player owner is unavailable");
            order.push_back(index);
        }
    } else {
        for(std::size_t i=0;i<roster.Slots().size();++i)if(roster.Slots()[i].inventory_enabled)order.push_back(i);
        std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){
            return std::bit_cast<std::int32_t>(roster.Slots()[a].script_index)<
                   std::bit_cast<std::int32_t>(roster.Slots()[b].script_index);
        });
    }
    std::vector<CombatGuest> guests;
    if(!rules.guests.empty()){
        if(!formation_detail::snapshot)throw std::logic_error("guest roster adapter unavailable");
        auto members=formation_detail::snapshot();
        for(const auto& key:rules.guests){
            const auto it=std::find_if(members.begin(),members.end(),[&](const auto& p){return p.key==key;});
            if(it!=members.end())guests.push_back(*it);
        }
    }
    // Non-temporary parties retain every original for reserves and growth.
    const auto* career=guests.size()==1 && !temporary_?formation_detail::career(&guests.front()):nullptr;
    if(career)limit_=static_cast<std::uint8_t>(std::min<unsigned>(rules.limit,career->limit));
    const auto baseSeats=std::min(order.size(),std::size_t(limit_)-guests.size());
    const auto guestSeat=career?std::min<std::size_t>(baseSeats,career->slot):baseSeats;
    const auto position=order.size()+guests.size()==1?1u:6u;
    for(const auto index:order){
        if(prepare_source)prepare_source(static_cast<std::uint32_t>(index));
        const auto& binding=bindings[index];
        const auto& source=roster.Slots()[index];
        // Resolve the live scene costume after preparation, on every Start.
        // CombatPlayerModel independently checks it against the copied Role.
        const auto& model=source.role.Text("RA_MODEL");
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
        const auto priority=temporary_?static_cast<std::uint32_t>(players_.size()):source.script_index;
        const auto initial=!guests.empty() ?
            (players_.size()<baseSeats?static_cast<unsigned>(players_.size()+(players_.size()>=guestSeat?1u:0u)):limit_) :
            (on_created && position==6u?priority:position);
        players_.push_back({static_cast<std::uint32_t>(index),initial,token,std::move(player),stat_binding});
        if(on_created)on_created(token);
    }
    for(std::size_t n=0;n<guests.size();++n){
        const auto& guest=guests[n];
        const auto& slots=roster.Slots();
        const auto it=std::find_if(slots.begin(),slots.end(),[&](const auto& p){
            return p.combat_source.Ready() && p.combat_source.Role().texts[2]==guest.model;
        });
        const auto& proto=it==slots.end()?slots.at(order.at(0)):*it;
        auto* events=bindings.front().extensions.at(n);
        auto* activation=bindings.front().activation;
        if(!events || (model_pool_ && !activation))throw std::logic_error("guest stage services unavailable");
        const auto instance=static_cast<std::uint32_t>(n+4);
        auto player=std::make_unique<CombatPlayerModel>(proto,guest,instance,*events);
        players_.reserve(players_.size()+1);
        const auto token=registry_.Register(*player);
        auto* stat=dynamic_cast<ICombatPlayerStatBinding*>(events);
        try{
            if(stat)stat->BindActor(registry_,token,*player);
            try{if(model_pool_)player->BindCache(registry_,token,*model_pool_,*activation);}
            catch(...){if(stat)stat->UnbindActor(registry_,token,*player);throw;}
        }catch(...){registry_.Unregister(token);throw;}
        players_.push_back({instance,static_cast<unsigned>(guestSeat+n),token,std::move(player),stat});
        if(on_created)on_created(token);
    }
}
void CombatRoster::SetPlayerPosition(std::uint32_t actor,std::uint32_t position){
    if(position>=limit_)throw std::out_of_range("invalid Combat Player stage position");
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
