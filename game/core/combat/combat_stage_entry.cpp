#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/characters/actor_manager_combat_actor_events.h"
#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
CombatStageEntry::CombatStageEntry(CombatRoster& roster,pal4::NativeScriptEventRouter& router,ICombatStageServices& services)
    :CombatStageEntry(roster,router,&services){}
CombatStageEntry::CombatStageEntry(CombatRoster& roster,pal4::NativeScriptEventRouter& router)
    :CombatStageEntry(roster,router,nullptr){}
CombatStageEntry::CombatStageEntry(CombatRoster& roster,pal4::NativeScriptEventRouter& router,ICombatStageServices* services)
    :roster_(roster),router_(router),services_(services){
    if(roster_.stage_bound_ || roster_.busy_)throw std::logic_error("Combat roster already bound");
    if(roster_.HasModelPool()!=HasWorld())throw std::logic_error("Combat roster and stage model ownership differ");
    try {
        subscriptions_[0]=router_.Subscribe(router_.Key("me_join_stage"),2,[this](std::uint32_t actor){
            if(visiting_)throw std::logic_error("Combat stage mutated during traversal");
            (void)Resolve(actor);
            stage_.reserve(stage_.size()+1);stage_leases_.reserve(stage_leases_.size()+1);
            auto lease=roster_.registry_.Retain(actor);
            stage_.push_back(actor);stage_leases_.push_back(std::move(lease));
        });
        subscriptions_[1]=router_.Subscribe(router_.Key("me_leave_stage"),2,[this](std::uint32_t actor){
            if(visiting_)throw std::logic_error("Combat stage mutated during traversal");
            (void)Resolve(actor);const auto it=std::find(stage_.begin(),stage_.end(),actor);
            if(it!=stage_.end()){
                const auto index=static_cast<std::size_t>(it-stage_.begin());
                stage_.erase(it);stage_leases_.erase(stage_leases_.begin()+index);
            }
        });
        subscriptions_[2]=router_.Subscribe(router_.Key("combat_over"),2,[](std::uint32_t){}); // Original 57B8D0 RET.
        subscriptions_[3]=router_.Subscribe(router_.Key("re_join_stage"),2,[this](std::uint32_t actor){
            if(visiting_)throw std::logic_error("Combat stage mutated during traversal");
            if(player_stage_.size()>=roster_.FormationLimit() ||
               std::find(player_stage_.begin(),player_stage_.end(),actor)!=player_stage_.end())
                throw std::logic_error("duplicate Player or full Combat formation");
            (void)ResolvePlayer(actor);player_stage_.reserve(player_stage_.size()+1);player_stage_leases_.reserve(player_stage_leases_.size()+1);
            auto lease=roster_.registry_.Retain(actor);player_stage_.push_back(actor);player_stage_leases_.push_back(std::move(lease));
        });
        subscriptions_[4]=router_.Subscribe(router_.Key("re_leave_stage"),2,[this](std::uint32_t actor){
            if(visiting_)throw std::logic_error("Combat stage mutated during traversal");
            (void)ResolvePlayer(actor);const auto it=std::find(player_stage_.begin(),player_stage_.end(),actor);
            if(it!=player_stage_.end()){const auto index=static_cast<std::size_t>(it-player_stage_.begin());
                player_stage_.erase(it);player_stage_leases_.erase(player_stage_leases_.begin()+index);}
        });
        subscriptions_[5]=router_.Subscribe(router_.Key("combat_over"),2,[](std::uint32_t){}); // Original Player 57B8D0 RET.
    } catch(...) { Unsubscribe();throw; }
    roster_.stage_bound_=true;
}
CombatPlayerModel& CombatStageEntry::ResolvePlayer(std::uint32_t actor) const {
    if(closed_ || !actor || !roster_.registry_.Contains(actor) || roster_.registry_.Kind(actor)!=CombatActorKind::player ||
       std::none_of(roster_.players_.begin(),roster_.players_.end(),[actor](const auto& entry){return entry.actor==actor;}))
        throw std::out_of_range("invalid Combat Player stage actor");
    return roster_.registry_.Player(actor);
}
void CombatStageEntry::JoinPlayer(std::uint32_t actor){
    auto& player=ResolvePlayer(actor);if(busy_ || visiting_)throw std::logic_error("Combat stage entry reentered");
    if(services_ && !router_.SubscriptionMatches(services_->PlayerSceneJoinSubscription(),"re_join_scene",3))
        throw std::logic_error("Combat Player world scene subscription is unbound");
    const auto entry=std::find_if(roster_.players_.begin(),roster_.players_.end(),[actor](const auto& value){return value.actor==actor;});
    if(entry==roster_.players_.end())throw std::logic_error("Combat Player roster entry disappeared");
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{busy_};busy_=true;
    if(services_)player.Cache().EnterStage(router_,entry->position);
    else (void)router_.Dispatch("re_join_stage",actor);
}
void CombatStageEntry::LeavePlayer(std::uint32_t actor){
    auto& player=ResolvePlayer(actor);if(busy_ || visiting_)throw std::logic_error("Combat stage leave reentered");
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{busy_};busy_=true;
    if(services_)player.Cache().LeaveStage(router_);
    else (void)router_.Dispatch("re_leave_stage",actor);
}
CombatStageEntry::~CombatStageEntry(){Unsubscribe();if(!closed_)roster_.stage_bound_=false;}
void CombatStageEntry::Unsubscribe() noexcept {
    for(auto& subscription:subscriptions_){if(subscription)(void)router_.Unsubscribe(subscription);subscription=0;}
}
CombatMonsterModel& CombatStageEntry::Resolve(std::uint32_t actor) const {
    if(closed_ || !actor || !roster_.registry_.Contains(actor) ||
       roster_.registry_.Kind(actor)!=CombatActorKind::monster ||
       std::find(roster_.monster_tokens_.begin(),roster_.monster_tokens_.end(),actor)==roster_.monster_tokens_.end())
        throw std::out_of_range("invalid Combat stage actor");
    return roster_.registry_.Monster(actor);
}
void CombatStageEntry::Join(std::uint32_t actor){
    auto& model=Resolve(actor);
    if(busy_ || visiting_)throw std::logic_error("Combat stage entry reentered");
    if(services_ && !router_.SubscriptionMatches(services_->SceneJoinSubscription(),"me_join_scene",3))
        throw std::logic_error("Combat world scene subscription is unbound");
    struct Guard{bool& busy;~Guard(){busy=false;}} guard{busy_};busy_=true;
    class JoinServices final:public ICombatMonsterJoinServices {
    public:
        JoinServices(CombatStageEntry& owner,CombatMonsterModel& model,std::uint32_t actor)
            :owner_(owner),model_(model),actor_(actor){}
        void RefreshModel() override{if(owner_.HasWorld())model_.ModelBinding().Refresh();}
        std::uint32_t JoinStage() override{
            const auto before=owner_.stage_.size();
            const auto result=owner_.router_.Dispatch("me_join_stage",actor_);
            if(owner_.stage_.size()!=before+1 || owner_.stage_.back()!=actor_)
                throw std::logic_error("Combat stage event was not delivered synchronously");
            return result;
        }
        std::uint32_t JoinScene() override{return owner_.router_.Dispatch("me_join_scene",actor_);}
    private:CombatStageEntry& owner_;CombatMonsterModel& model_;std::uint32_t actor_;
    } services(*this,model,actor);
    (void)model.JoinStageAndScene(services);
}
void CombatStageEntry::LeaveMonster(std::uint32_t actor){
    (void)Resolve(actor);if(busy_ || visiting_)throw std::logic_error("Combat stage leave reentered");
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{busy_};busy_=true;
    class Leave final : public IActorManagerCombatJoinRuntime {
        pal4::NativeScriptEventRouter& router;
    public:
        explicit Leave(pal4::NativeScriptEventRouter& value):router(value){}
        std::uint32_t DispatchActor(std::string_view event,std::uint32_t id,std::uint32_t mode) override{
            if(mode!=1u)throw std::invalid_argument("Combat Monster leave mode");
            return router.Dispatch(event,id);
        }
        std::uint32_t InvokeActorSlot48(std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected Combat leave getter");}
        void InvokeActorSlot68(std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected Combat leave setter");}
        void InvokeActorSlot580(std::uint32_t) override{throw std::logic_error("unexpected Combat leave model refresh");}
    } leave(router_);
    (void)ActorManagerCombatActorEvents::LeaveStageAndScene(actor,leave);
}
const std::vector<std::uint32_t>& CombatStageEntry::Stage() const noexcept{return stage_;}
std::vector<std::uint32_t> CombatStageEntry::FirstMonsters()const{std::vector<std::uint32_t> result;result.reserve(roster_.Monsters().size());for(std::size_t i=0;i<roster_.Monsters().size();++i)result.push_back(roster_.MonsterActor(i));return result;}
std::vector<std::uint32_t> CombatStageEntry::FirstPlayers()const{std::vector<std::uint32_t> result;result.reserve(roster_.Players().size());for(const auto& player:roster_.Players())result.push_back(player.actor);return result;}
const std::vector<std::uint32_t>& CombatStageEntry::PlayerStage() const noexcept{return player_stage_;}
void CombatStageEntry::VisitPlayers(const std::function<void(std::uint32_t)>& visitor){
    if(closed_ || visiting_ || !visitor)throw std::logic_error("Combat stage traversal unavailable");
    visiting_=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{visiting_};
    for(const auto actor:player_stage_)visitor(actor);
}
void CombatStageEntry::VisitMonsters(const std::function<void(std::uint32_t)>& visitor){
    if(closed_ || visiting_ || !visitor)throw std::logic_error("Combat stage traversal unavailable");
    visiting_=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{visiting_};
    for(const auto actor:stage_)visitor(actor);
}
void CombatStageEntry::Close(){
    if(closed_)return;
    if(busy_ || visiting_ || !stage_.empty() || !player_stage_.empty())throw std::logic_error("Combat stage still active");
    Unsubscribe();
    roster_.stage_bound_=false;closed_=true;
}
}
