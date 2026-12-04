#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/scripting/native_script_event_router.h"
#include "core/characters/actor_manager_action_events.h"
#include "core/characters/actor_manager_state_events.h"
#include "core/characters/actor_facet_event_record.h"
#include <array>
#include <map>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
struct CombatActorActionEvents::Impl final : IActorManagerActionLifecycleRuntime,
    IActorManagerStateEventRuntime {
    static constexpr std::uint32_t actor_address=0x1000u,property_address=0x2000u;
    CombatActorRegistry& registry;NativeScriptEventRouter& router;CombatSkillSystemOwner& skills;
    CombatSkillExecution& execution;CombatSystemManagerEvents& manager;
    std::map<std::uint32_t,std::uint32_t> records;std::uint32_t next{1},actor{};
    const std::function<void(std::uint32_t,std::uint32_t)>* refresh_motion{};
    Impl(CombatActorRegistry& r,NativeScriptEventRouter& e,CombatSkillSystemOwner& s,
        CombatSkillExecution& x,CombatSystemManagerEvents& m):registry(r),router(e),skills(s),execution(x),manager(m){
        static const int domain{};router.ClaimTypedPayloadOwner(this,&domain);
    }
    ~Impl(){router.ReleaseTypedPayloadOwner(this);}
    struct Scope {
        Impl& p;std::uint32_t previous;CombatActorRegistry::Lease lease;
        Scope(Impl& p,std::uint32_t a):p(p),previous(p.actor),lease(p.registry.Retain(a)){
            (void)p.manager.ActionState(a);p.actor=a;
        }
        ~Scope(){p.actor=previous;}
    };
    void Check(std::uint32_t a)const{if(!actor || a!=actor_address)throw std::logic_error("foreign Combat action lifecycle actor");}
    std::uint32_t Emit(std::string_view name,std::uint32_t mode){
        if(!actor || mode!=1 || !next)throw std::logic_error("Combat lifecycle event identity");
        const auto token=next++;records.emplace(token,actor);
        struct Retire{Impl& p;std::uint32_t token;~Retire(){p.records.erase(token);}} retire{*this,token};
        return router.DispatchTyped(name,token,this);
    }
    std::uint32_t ReadWord(std::uint32_t a) override {
        if(!actor)throw std::logic_error("Combat lifecycle is idle");
        if(a==actor_address+800u)return property_address;
        if(a==actor_address+828u)return manager.ActionState(actor);
        throw std::out_of_range("Combat lifecycle read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {
        if(!actor || a!=actor_address+828u)throw std::out_of_range("Combat lifecycle state write");
        manager.SetActionState(actor,v);
    }
    void TouchSkillSystem(std::uint32_t a,std::uint32_t) override {Check(a);(void)skills.SkillSystemAddress();}
    std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> payload,std::uint32_t mode) override {
        if((name!="ae_state_changed" && name!="ae_defende" && name!="ae_fleeing" && name!="ae_flee_fail") || payload.size()!=1 || payload[0]!=actor_address+716u)throw std::logic_error("Combat state event payload");
        return Emit(name,mode);
    }
    std::uint32_t Dispatch(std::string_view name,std::uint32_t a,std::uint32_t mode) override {
        Check(a);if(name!="ae_start_action" && name!="ae_end_action")throw std::logic_error("Combat action event name");return Emit(name,mode);
    }
    void HandleEvent14(std::uint32_t a,std::uint32_t state,std::uint32_t flag) override {
        Check(a);(void)ActorManagerStateEvents::SetState(a,state,flag!=0,*this);
    }
    std::uint32_t InvokePropertySlot(std::uint32_t p,std::uint32_t slot,std::uint32_t a,std::uint32_t) override {
        Check(a);if(p!=property_address || (slot!=28 && slot!=32))throw std::logic_error("unsupported Combat lifecycle property slot");
        return slot==28?execution.Property(actor).Forward28(actor,std::array{actor}).eax:execution.Property(actor).Forward32(actor,std::array{actor}).eax;
    }
    void InvokeActorSlot396(std::uint32_t a,std::uint32_t flag) override {Check(a);if(!refresh_motion || !*refresh_motion)throw std::logic_error("Combat action motion refresh is not bound");(*refresh_motion)(actor,flag);}
    std::uint32_t InvokeProperty(std::uint32_t p,std::uint32_t slot,std::uint32_t a) override {
        Check(a);if(p!=property_address || slot!=84u)throw std::logic_error("unsupported Combat state property");
        auto& chain=execution.Property(actor);return chain.Forward84(actor,std::array{chain.ActorImage()}).eax;
    }
    void ResetObjectProperties(std::uint32_t) override {throw std::logic_error("unsupported Combat state reset");}
    void InvokeActorSlot(std::uint32_t,std::uint32_t) override {throw std::logic_error("unsupported Combat state actor slot");}
};
CombatActorActionEvents::CombatActorActionEvents(CombatActorRegistry& r,NativeScriptEventRouter& e,CombatSkillSystemOwner& s,CombatSkillExecution& x,CombatSystemManagerEvents& m):impl_(std::make_unique<Impl>(r,e,s,x,m)){m.BindActorActionEvents(*this);}
CombatActorActionEvents::~CombatActorActionEvents(){impl_->manager.UnbindActorActionEvents(*this);}
void CombatActorActionEvents::SetState(std::uint32_t actor,std::uint32_t state,bool notify){Impl::Scope scope(*impl_,actor);(void)ActorManagerStateEvents::SetState(Impl::actor_address,state,notify,*impl_);}
void CombatActorActionEvents::EmitStateChanged(std::uint32_t actor){Impl::Scope scope(*impl_,actor);(void)impl_->Emit("ae_state_changed",1u);}
void CombatActorActionEvents::StartAction(std::uint32_t actor){Impl::Scope scope(*impl_,actor);(void)ActorManagerActionEvents::StartAction(Impl::actor_address,*impl_);}
void CombatActorActionEvents::Defend(std::uint32_t actor){Impl::Scope scope(*impl_,actor);(void)ActorManagerStateEvents::Defend(Impl::actor_address,*impl_);}
void CombatActorActionEvents::BeginFlee(std::uint32_t actor){Impl::Scope scope(*impl_,actor);(void)ActorManagerStateEvents::BeginFlee(Impl::actor_address,*impl_);}
void CombatActorActionEvents::FleeFailed(std::uint32_t actor){Impl::Scope scope(*impl_,actor);(void)ActorManagerStateEvents::FleeFailed(Impl::actor_address,*impl_);}
void CombatActorActionEvents::EndAction(std::uint32_t actor,const std::function<void(std::uint32_t,std::uint32_t)>& motion){
    Impl::Scope scope(*impl_,actor);if(impl_->refresh_motion)throw std::logic_error("Combat end action reentered");
    if(impl_->manager.ActionState(actor)==2u && !motion)throw std::invalid_argument("Combat action motion refresh is not bound");
    impl_->refresh_motion=&motion;struct Reset{Impl& p;~Reset(){p.refresh_motion=nullptr;}} reset{*impl_};
    (void)ActorManagerActionEvents::EndAction(Impl::actor_address,*impl_);
}
bool CombatActorActionEvents::OwnsCurrentPayload(std::uint32_t token)const noexcept{return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->records.contains(token);}
std::uint32_t CombatActorActionEvents::Actor(std::uint32_t token)const{if(!OwnsCurrentPayload(token))throw std::out_of_range("expired or foreign Combat lifecycle event");return impl_->records.at(token);}
std::uint32_t CombatActorActionEvents::Facet(std::uint32_t token)const{return Actor(token)+ActorFacetEventRecord::kActorFacetOffset;}
}
