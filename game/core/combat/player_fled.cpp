#include "core/combat/player_fled.h"
#include "core/characters/actor_manager_state_events.h"
#include "core/combat/combat_actor_event_callbacks.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_events.h"
#include <array>
#include <stdexcept>

namespace pal4::portable {
struct ChapterCombatPlayerFled::Impl final:IActorManagerStateEventRuntime,ICombatActorFledRuntime {
    static constexpr std::uint32_t image=0x1000u;
    ChapterCombatSystemOwner& system;CombatStartOwner& start;CombatSkillExecution& skills;
    CombatSystemManagerEvents& manager;CombatActorActionEvents& actions;ChapterCombatStatsActors& stats;NativeScriptEventRouter& router;
    std::uint32_t actor{},payload{},subscription{};bool busy{},handling{},closed{};
    std::function<void(std::uint32_t)> monster_fled;
    Impl(ChapterCombatSystemOwner& s,CombatStartOwner& a,CombatSkillExecution& sk,CombatSystemManagerEvents& m,
         CombatActorActionEvents& ev,ChapterCombatStatsActors& st,NativeScriptEventRouter& r)
        :system(s),start(a),skills(sk),manager(m),actions(ev),stats(st),router(r){
        if(!skills.SkillSystemAddress())throw std::logic_error("Player Fled requires the actual SkillSystem");
        subscription=router.Subscribe(router.Key("ae_fleed"),2u,[this](std::uint32_t p){Handle(p);});
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    void Require(std::uint32_t value)const{if(!busy || value!=image)throw std::invalid_argument("foreign Player Fled actor");}
    void TouchSkillSystem(std::uint32_t a,std::uint32_t state)override{Require(a);if(state>7u || !skills.SkillSystemAddress())throw std::logic_error("Player Fled SkillSystem unavailable");}
    void WriteWord(std::uint32_t a,std::uint32_t value)override{if(a!=image+828u)throw std::invalid_argument("Player Fled state field");Require(image);manager.SetActionState(actor,value);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==image+800u){Require(image);return skills.Property(actor).PropertyRoot();}
        if(a==image+804u && handling)return 1u;
        throw std::invalid_argument("Player Fled read field");
    }
    std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,std::uint32_t mode)override{
        if(!busy || mode!=1u || values.size()!=1 || values[0]!=image+716u)throw std::invalid_argument("Player Fled event payload");
        if(name=="ae_state_changed"){actions.EmitStateChanged(actor);return 0;}
        if(name=="ae_fleed")return stats.DispatchActorEvent(name,actor);
        throw std::invalid_argument("Player Fled event name");
    }
    std::uint32_t InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t value)override{
        Require(value);auto& chain=skills.Property(actor);
        if(slot!=80u || property!=chain.PropertyRoot())throw std::invalid_argument("Player Fled property slot");
        return chain.Forward80(actor,std::array{chain.ActorImage()}).eax;
    }
    void ResetObjectProperties(std::uint32_t)override{throw std::logic_error("unexpected Player Fled reset");}
    void InvokeActorSlot(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Player Fled actor slot");}
    std::uint32_t ActorFromFacet(std::uint32_t value)override{
        if(!handling || value!=payload || !stats.OwnsCurrentPayload(value) || stats.Actor(value)!=actor)
            throw std::invalid_argument("foreign Player Fled facet event");
        return image;
    }
    bool IsLastActor(std::uint32_t)override{throw std::logic_error("Monster Fled is not bound by Player owner");}
    void SetActorState(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Monster Fled is not bound by Player owner");}
    std::uint8_t FinalizeActor(std::uint32_t)override{throw std::logic_error("Monster Fled is not bound by Player owner");}
    bool ReplaceActor(std::uint32_t)override{throw std::logic_error("Monster Fled is not bound by Player owner");}
    std::uint32_t DispatchResult(std::uint32_t result)override{
        if(!handling || result!=2u)throw std::invalid_argument("Player Fled combat result");
        auto& memory=system.Memory();const auto token=memory.Allocate(4u);
        struct Guard{ObjectMemory& memory;std::uint32_t token;~Guard(){(void)memory.Free(token);}} guard{memory,token};
        memory.WriteDword(token,result);return router.Dispatch("combat_over",token);
    }
    void Handle(std::uint32_t value){
        if(closed || handling || !stats.OwnsCurrentPayload(value))throw std::logic_error("unsupported or reentered Combat Fled event");
        const auto event_actor=stats.Actor(value);
        if(busy && actor!=event_actor)throw std::logic_error("foreign Combat Fled event");
        if(start.Registry().Kind(event_actor)==CombatActorKind::monster){
            if(!monster_fled)throw std::logic_error("Monster Fled result is not bound");
            monster_fled(event_actor);return;
        }
        auto lease=start.Registry().Retain(event_actor);const auto previous=actor;
        actor=event_actor;handling=true;payload=value;
        struct Guard{Impl& self;std::uint32_t previous;~Guard(){self.actor=previous;self.handling=false;self.payload=0;}} guard{*this,previous};
        (void)CombatActorEventCallbacks::HandleFled(value,*this);
    }
    void Close(){if(closed)return;if(busy || handling)throw std::logic_error("Player Fled owner is dispatching");
        if(subscription && !router.Unsubscribe(subscription))throw std::logic_error("Player Fled subscription disappeared");
        subscription=0;closed=true;}
};
ChapterCombatPlayerFled::ChapterCombatPlayerFled(ChapterCombatSystemOwner& s,CombatStartOwner& a,CombatSkillExecution& sk,
    CombatSystemManagerEvents& m,CombatActorActionEvents& ev,ChapterCombatStatsActors& st,NativeScriptEventRouter& r)
    :impl_(std::make_unique<Impl>(s,a,sk,m,ev,st,r)){}
ChapterCombatPlayerFled::~ChapterCombatPlayerFled()=default;
void ChapterCombatPlayerFled::Fled(std::uint32_t actor){auto& p=*impl_;
    if(p.closed || p.busy || (p.start.Registry().Kind(actor)==CombatActorKind::monster && !p.monster_fled))throw std::invalid_argument("Combat Fled actor unavailable");
    auto lease=p.start.Registry().Retain(actor);(void)p.manager.ActionState(actor);p.actor=actor;p.busy=true;
    struct Guard{Impl& self;~Guard(){self.actor=0;self.busy=false;}} guard{p};
    (void)ActorManagerStateEvents::Fled(Impl::image,p);
}
void ChapterCombatPlayerFled::BindMonsterFled(std::function<void(std::uint32_t)> callback){
    if(!callback || impl_->closed || impl_->monster_fled)throw std::invalid_argument("invalid Monster Fled callback");
    impl_->monster_fled=std::move(callback);
}
void ChapterCombatPlayerFled::Close(){impl_->Close();}
}
