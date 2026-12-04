#include "core/combat/combat_actor_death_lifecycle.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/characters/actor_manager_state_events.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace pal4::portable {
struct CombatActorDeathLifecycle::Impl final:IActorManagerStateEventRuntime {
    static constexpr std::uint32_t image=0x1000u,actor_base=0x80000000u,stride=0x1000u;
    CombatActorRegistry& registry;CombatSkillExecution& skills;CombatActorActionEvents& actions;
    CombatSystemManagerEvents& manager;ChapterCombatStatsActors& events;CombatDeathStateReset& reset;
    std::uint32_t actor{},cause{};bool busy{};
    Impl(CombatActorRegistry& r,CombatSkillExecution& s,CombatActorActionEvents& a,
         CombatSystemManagerEvents& m,ChapterCombatStatsActors& e,CombatDeathStateReset& x)
        :registry(r),skills(s),actions(a),manager(m),events(e),reset(x){manager.BindDeathEventRecords(events);}
    ~Impl(){manager.UnbindDeathEventRecords(events);}
    void Check(std::uint32_t a)const{if(!busy || a!=image)throw std::invalid_argument("foreign Combat death actor");}
    void TouchSkillSystem(std::uint32_t a,std::uint32_t state)override{Check(a);if(state>7u)throw std::invalid_argument("death actor state");(void)skills.SkillSystemAddress();}
    void WriteWord(std::uint32_t a,std::uint32_t value)override{if(!busy || a!=image+828u)throw std::out_of_range("death actor state word");manager.SetActionState(actor,value);}
    std::uint32_t ReadWord(std::uint32_t a)override{if(!busy || a!=image+800u)throw std::out_of_range("death property word");return skills.Property(actor).PropertyRoot();}
    std::uint32_t InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t a)override{
        Check(a);auto& chain=skills.Property(actor);if(property!=chain.PropertyRoot() || slot!=88u)throw std::invalid_argument("death property receiver");
        return chain.Forward88(actor,std::array{chain.ActorImage()}).eax;
    }
    void ResetObjectProperties(std::uint32_t a)override{Check(a);reset.Reset(actor);}
    void InvokeActorSlot(std::uint32_t a,std::uint32_t slot)override{
        Check(a);if(slot==584u){skills.CleanupActorSkills(actor);return;}
        if(slot==276u){
            if(registry.Kind(actor)==CombatActorKind::player)(void)skills.RebuildPlayerStats(actor);
            else (void)registry.Monster(actor).RebuildStats();
            return;
        }
        throw std::invalid_argument("unsupported death lifecycle actor slot");
    }
    std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> payload,std::uint32_t mode)override{
        if(!busy || mode!=1u || payload.empty() || payload[0]!=image+716u)throw std::invalid_argument("death lifecycle event");
        if(name=="ae_state_changed" && payload.size()==1u){actions.EmitStateChanged(actor);return 0;}
        if(name=="ae_become_dead" && payload.size()==2u && payload[1]==actor_base+cause*stride)
            return events.DispatchActorEvent(name,actor,cause);
        throw std::invalid_argument("unsupported death lifecycle event");
    }
};
CombatActorDeathLifecycle::CombatActorDeathLifecycle(CombatActorRegistry& r,CombatSkillExecution& s,
    CombatActorActionEvents& a,CombatSystemManagerEvents& m,ChapterCombatStatsActors& e,CombatDeathStateReset& x)
    :impl_(std::make_unique<Impl>(r,s,a,m,e,x)){}
CombatActorDeathLifecycle::~CombatActorDeathLifecycle()=default;
void CombatActorDeathLifecycle::BecomeDead(std::uint32_t actor,std::uint32_t cause){
    auto& p=*impl_;if(p.busy)throw std::logic_error("Combat death lifecycle reentered");
    auto actor_lease=p.registry.Retain(actor);auto cause_lease=p.registry.Retain(cause);
    const auto kind=p.registry.Kind(actor);
    const auto& collection=kind==CombatActorKind::player?p.registry.Player(actor).Skills():p.registry.Monster(actor).Skills();
    const auto passive=kind==CombatActorKind::monster?p.registry.Monster(actor).PassiveSkillIds().size():0u;
    const bool equipped_skill=kind==CombatActorKind::player && std::any_of(
        p.registry.Player(actor).EquipmentInstances().begin(),p.registry.Player(actor).EquipmentInstances().end(),
        [](const auto& item){return item.snapshot.skill!=0u;});
    if((kind==CombatActorKind::monster && (!collection.Empty() || passive)) || equipped_skill)
        throw std::logic_error("Combat death has unsupported skill ownership: actor="+std::to_string(actor)+
            " cause="+std::to_string(cause)+" kind="+(kind==CombatActorKind::player?"player":"monster")+
            " timed="+std::to_string(collection.Timed().size())+" permanent="+std::to_string(collection.Permanent().size())+
            " passive="+std::to_string(passive)+" equipment_skill="+std::to_string(equipped_skill));
    if(cause>0x7ffffu)throw std::overflow_error("Combat death cause token");
    (void)p.manager.ActionState(actor);p.reset.Validate(actor);
    p.actor=actor;p.cause=cause;p.busy=true;
    struct Guard{Impl& p;~Guard(){p.actor=0;p.cause=0;p.busy=false;}} guard{p};
    (void)ActorManagerStateEvents::BecomeDead(Impl::image,Impl::actor_base+cause*Impl::stride,p);
}
}
