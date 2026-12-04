#include "core/combat/combat_monster_ready_owner.h"
#include "core/combat/combat_extended_actor_callbacks.h"
#include "core/characters/actor_manager_data_events.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_system_manager_events.h"
#include <bit>
#include <algorithm>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
struct CombatMonsterReadyOwner::Impl final:pal4::ICombatMonsterReadyRuntime,pal4::IActorReadyCandidateRuntime {
    ChapterCombatSystemOwner& system;CombatActorRegistry& actors;CombatActorStateQueries& states;
    CombatJointEventOwner& events;CombatSkillExecution& skills;CombatStageEntry& stage;
    CombatSystemManagerEvents& manager;pal4::NativeScriptEventRouter& router;ICombatMonsterAi& ai;
    std::uint32_t subscription{},actor{},payload{};
    std::vector<std::uint32_t> candidates;std::size_t cursor{};
    Impl(ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatActorStateQueries& q,CombatJointEventOwner& e,
         CombatSkillExecution& k,CombatStageEntry& t,CombatSystemManagerEvents& m,pal4::NativeScriptEventRouter& r,ICombatMonsterAi& x)
        :system(s),actors(a),states(q),events(e),skills(k),stage(t),manager(m),router(r),ai(x){
        subscription=router.Subscribe(router.Key("me_can_take_action"),2u,[this](std::uint32_t event){Handle(event);});
    }
    ~Impl(){if(actor)std::terminate();if(subscription)(void)router.Unsubscribe(subscription);}
    void Require(std::uint32_t a)const{if(!actor || a!=actor)throw std::invalid_argument("foreign Monster ready actor");}
    void Handle(std::uint32_t event){
        if(actor || !events.OwnsActor(event))throw std::logic_error("Monster ready event reentered or foreign");
        const auto id=events.DecodeActor(event);if(actors.Kind(id)!=CombatActorKind::monster)throw std::invalid_argument("Monster ready event actor");
        auto lease=actors.Retain(id);actor=id;payload=event;
        struct Guard{Impl& p;~Guard(){p.candidates.clear();p.cursor=0u;p.actor=p.payload=0u;}} guard{*this};
        (void)pal4::CombatExtendedActorCallbacks::HandleActorCombatEvent(event,*this);
    }
    std::uint32_t ActorFromFacet(std::uint32_t event)override{if(event!=payload || !actor)throw std::invalid_argument("Monster ready payload");return actor;}
    bool ProcessReadyCandidate(std::uint32_t a)override{Require(a);return pal4::ActorManagerDataEvents::Process(a,*this);}
    std::uint32_t CombatSystem()override{return system.Token();}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==actor+804u)return 2u;
        if(address==actor+800u)return skills.Property(actor).PropertyRoot();
        if(address==system.Token()+432u || address==system.Token()+436u || address==system.Token()+448u)return system.ReadWord(address);
        throw std::out_of_range("Monster ready word");
    }
    void FinalizeActor(std::uint32_t a)override{Require(a);ai.Process(a);}
    std::uint32_t ResetActionComponent(std::uint32_t component)override{if(component!=actor+716u)throw std::invalid_argument("Monster ready facet");manager.SetProgress(actor,0.f);return 0u;}
    std::uint32_t ActorId(std::uint32_t a)override{Require(a);return std::bit_cast<std::uint32_t>(actors.Monster(a).Id());}
    std::uint32_t ActorSecondaryId(std::uint32_t a)override{Require(a);return manager.TurnCount(a);}
    bool IsActorReady(std::uint32_t a)override{Require(a);const auto& roster=stage.Stage();if(std::find(roster.begin(),roster.end(),a)==roster.end())throw std::invalid_argument("Monster ready source outside stage");const auto state=manager.ActionState(a);return (state==1u || state==2u || state==5u) && states.SecondaryState(a)!=3u;}
    std::uint32_t CreateIterator(std::uint32_t a)override{Require(a);if(!candidates.empty() || cursor)throw std::logic_error("Monster ready iterator active");candidates=stage.PlayerStage();return 1u;}
    bool IteratorAtEnd(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Monster ready iterator");return cursor>=candidates.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Monster ready iterator");return candidates[cursor];}
    bool ObjectCheckState3(std::uint32_t a)override{return states.SecondaryState(a)==3u;}
    void IteratorNext(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Monster ready iterator");++cursor;}
    void DestroyIterator(std::uint32_t i,std::uint32_t flags)override{if(i!=1u || flags!=1u)throw std::invalid_argument("Monster ready iterator cleanup");candidates.clear();cursor=0;}
    std::uint32_t InvokePropertySlot(std::uint32_t p,std::uint32_t slot,std::uint32_t a,std::uint32_t arg)override{Require(a);auto& chain=skills.Property(a);if(p!=chain.PropertyRoot() || slot!=4u || arg)throw std::invalid_argument("Monster ready property call");return chain.AllowsAction(std::bit_cast<std::int32_t>(chain.ActorImage()))?1u:0u;}
    std::uint32_t ScriptEventRouter()override{return 1u;}
    std::uint32_t ProcessValueEvent(std::uint32_t r,std::uint32_t descriptor,std::uint32_t value,std::uint32_t mode)override{
        if(r!=1u || descriptor!=0x8b8b8cu || mode!=1u)throw std::invalid_argument("Monster VIP event");
        auto& memory=system.Memory();const auto token=memory.Allocate(4u);
        struct Guard{ObjectMemory& memory;std::uint32_t token;~Guard(){(void)memory.Free(token);}} guard{memory,token};
        memory.WriteDword(token,value);return router.Dispatch("combat_over",token);
    }
};
CombatMonsterReadyOwner::CombatMonsterReadyOwner(ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatActorStateQueries& q,CombatJointEventOwner& e,CombatSkillExecution& k,CombatStageEntry& t,CombatSystemManagerEvents& m,pal4::NativeScriptEventRouter& r,ICombatMonsterAi& x):impl_(std::make_unique<Impl>(s,a,q,e,k,t,m,r,x)){}
CombatMonsterReadyOwner::~CombatMonsterReadyOwner()=default;
}
