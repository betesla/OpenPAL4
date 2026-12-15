#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_actor_event_callbacks.h"
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct CombatMonsterStateEvents::Impl final : ICombatActorStateChangeRuntime {
    static constexpr std::uint32_t actor_handle=0x1000u,record_handle=0x2000u,system_handle=0x3000u;
    struct Receiver final:ICombatLiveStatEvents {
        Impl& owner;std::uint32_t actor;CombatActorRegistry::Lease lease;bool retired{};
        Receiver(Impl& o,std::uint32_t a):owner(o),actor(a),lease(o.registry.Retain(a)){}
        CombatMonsterModel& Model(){if(retired)throw std::logic_error("retired Combat stat receiver");return owner.registry.Monster(actor);}
        void MirrorCurrentStat4(std::int32_t value) override{owner.services.MirrorLevel(Model(),value);}
        void HealthStateChanged(std::int32_t previous,std::int32_t current) override{
            (void)Model();owner.Emit("me_state_changed",{actor,4,previous,current});
        }
        void BecameAlive() override{owner.services.BecomeAlive(Model(),actor);}
        void CurrentStatChanged(std::uint32_t index,std::int32_t previous,std::int32_t requested) override{
            (void)Model();owner.Emit("me_attr_int_ext_changed",{actor,index,previous,requested});
        }
    };
    CombatActorRegistry& registry;pal4::NativeScriptEventRouter& router;
    ICombatSystemState& system;ICombatMonsterStateServices& services;
    std::map<std::uint32_t,std::unique_ptr<Receiver>> receivers;
    std::map<std::uint32_t,CombatStatEventRecord> records;
    std::uint32_t next{1},subscription{};const CombatStatEventRecord* current{};
    Impl(CombatActorRegistry& r,pal4::NativeScriptEventRouter& e,ICombatSystemState& s,ICombatMonsterStateServices& v)
        :registry(r),router(e),system(s),services(v) {
        if(&services.CanonicalState()!=&system)throw std::invalid_argument("Combat state owner mismatch");
        router.ClaimTypedPayloadOwner(this);
        try{subscription=router.Subscribe(router.Key("me_state_changed"),3,[this](std::uint32_t token){Consume(token);});}
        catch(...){router.ReleaseTypedPayloadOwner(this);throw;}
    }
    ~Impl(){if(subscription)(void)router.Unsubscribe(subscription);router.ReleaseTypedPayloadOwner(this);}
    void Emit(std::string_view name,CombatStatEventRecord record){
        if(!next)throw std::overflow_error("Combat stat record token exhausted");
        auto lease=registry.Retain(record.actor);const auto token=next++;
        records.emplace(token,record);
        struct Guard{Impl& owner;std::uint32_t token;~Guard(){owner.records.erase(token);}} guard{*this,token};
        (void)router.DispatchTyped(name,token,this);
    }
    const CombatStatEventRecord& Record(std::uint32_t token) const {
        const auto it=records.find(token);
        if(router.CurrentTypedPayloadOwner()!=this || it==records.end())throw std::out_of_range("expired or foreign Combat stat event");
        return it->second;
    }
    void Consume(std::uint32_t token){
        if(router.CurrentTypedPayloadOwner()!=this)return;
        const auto& record=Record(token);
        const auto* previous=current;current=&record;
        struct Guard{Impl& owner;const CombatStatEventRecord* previous;~Guard(){owner.current=previous;}} guard{*this,previous};
        CombatActorEventCallbacks::HandleStateChange(record_handle,*this);
    }
    std::uint32_t ActorFromFacet(std::uint32_t event) override {
        if(!current || event!=record_handle)throw std::logic_error("foreign Combat state event");
        return actor_handle;
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(!current)throw std::logic_error("Combat state event unavailable");
        if(address==record_handle+4u)return current->index;
        if(address==actor_handle+804u)return 2u;
        if(address==system_handle+444u)return system.TargetId();
        throw std::out_of_range("Combat state event field");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address!=system_handle+508u)throw std::out_of_range("Combat state event write");
        system.SetState(value);
    }
    std::uint32_t CombatSystem() override{return system_handle;}
    bool CheckStateThree(std::uint32_t actor) override {
        if(!current || actor!=actor_handle)throw std::logic_error("foreign Combat state actor");
        return registry.Monster(current->actor).HealthState()==3;
    }
    std::uint32_t ActorId(std::uint32_t actor) override {
        if(!current || actor!=actor_handle)throw std::logic_error("foreign Combat state actor");
        return static_cast<std::uint32_t>(registry.Monster(current->actor).Id());
    }
};
CombatMonsterStateEvents::CombatMonsterStateEvents(CombatActorRegistry& registry,pal4::NativeScriptEventRouter& router,
    ICombatSystemState& state,ICombatMonsterStateServices& services):impl_(std::make_unique<Impl>(registry,router,state,services)){}
CombatMonsterStateEvents::~CombatMonsterStateEvents(){
    for(const auto& [actor,receiver]:impl_->receivers)if(!receiver->retired || impl_->registry.Contains(actor))std::terminate();
}
CombatLiveStats& CombatMonsterStateEvents::BindMonster(std::uint32_t actor,CombatMonsterModel& expected){
    auto& p=*impl_;auto& model=p.registry.Monster(actor);
    if(&model!=&expected)throw std::invalid_argument("foreign Combat monster stat owner");
    if(p.receivers.contains(actor))throw std::logic_error("Combat monster stat receiver already exists");
    auto receiver=std::make_unique<Impl::Receiver>(p,actor);auto* ptr=receiver.get();
    p.receivers.emplace(actor,std::move(receiver));
    try{return model.BindStats(*ptr);}catch(...){p.receivers.erase(actor);throw;}
}
void CombatMonsterStateEvents::RetireMonster(std::uint32_t actor){
    auto& p=*impl_;const auto it=p.receivers.find(actor);
    if(it==p.receivers.end() || it->second->retired)throw std::logic_error("unknown or retired Combat stat receiver");
    for(const auto& [token,record]:p.records){(void)token;if(record.actor==actor)throw std::logic_error("Combat stat event is dispatching");}
    it->second->retired=true;it->second->lease.Reset();
}
void CombatMonsterStateEvents::EmitParameterChange(std::uint32_t actor,std::uint32_t index,std::int32_t previous,std::int32_t current){
    impl_->Emit(impl_->registry.Kind(actor)==CombatActorKind::player?"re_attr_int_changed":"me_attr_int_changed",{actor,index,previous,current});
}
void CombatMonsterStateEvents::EmitPrimaryStateChange(std::uint32_t actor,std::int32_t previous,std::int32_t current){
    EmitStateChange(actor,1u,previous,current);
}
void CombatMonsterStateEvents::EmitStateChange(std::uint32_t actor,std::uint32_t index,std::int32_t previous,std::int32_t current){
    auto& p=*impl_;
    const auto kind=p.registry.Kind(actor);
    if(kind==CombatActorKind::monster){
        const auto it=p.receivers.find(actor);
        if(it==p.receivers.end() || it->second->retired)throw std::logic_error("Combat monster state receiver is absent");
    }
    p.Emit(kind==CombatActorKind::player?"re_state_changed":"me_state_changed",{actor,index,previous,current});
}
const CombatStatEventRecord& CombatMonsterStateEvents::Record(std::uint32_t token) const{return impl_->Record(token);}
bool CombatMonsterStateEvents::OwnsCurrentPayload(std::uint32_t token) const noexcept{
    return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->records.contains(token);
}
CombatMonsterStatStartServices::CombatMonsterStatStartServices(CombatMonsterStateEvents& events,ICombatActorStartServices& next):events_(events),next_(next){}
void CombatMonsterStatStartServices::ValidateReady(){next_.ValidateReady();}
void CombatMonsterStatStartServices::PreparePlayerSource(std::uint32_t index){next_.PreparePlayerSource(index);}
void CombatMonsterStatStartServices::PrepareMonster(CombatMonsterModel& model,std::uint32_t actor){(void)events_.BindMonster(actor,model);next_.PrepareMonster(model,actor);}
void CombatMonsterStatStartServices::PreparePlayer(CombatPlayerModel& model,std::uint32_t actor){next_.PreparePlayer(model,actor);}
void CombatMonsterStatStartServices::InitializeMonster(CombatMonsterModel& model,std::uint32_t actor,std::uint32_t slot,CombatStageEntry& stage){next_.InitializeMonster(model,actor,slot,stage);}
void CombatMonsterStatStartServices::InitializePlayer(CombatPlayerModel& model,std::uint32_t actor,std::uint32_t slot,CombatStageEntry& stage){next_.InitializePlayer(model,actor,slot,stage);}
}
