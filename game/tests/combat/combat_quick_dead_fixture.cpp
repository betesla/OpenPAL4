#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/effects/effect_playback.h"
#include <stdexcept>

namespace pal4::portable {
namespace {
struct EmptyDomain final:INativeCombatTaskDomain {
    bool Owns(std::uint32_t)const noexcept override{return false;}
    bool Ready(std::uint32_t)const override{throw std::logic_error("foreign task");}
    bool Enabled(std::uint32_t)const override{throw std::logic_error("foreign task");}
    void SetEnabled(std::uint32_t,bool)override{throw std::logic_error("foreign task");}
    std::uint32_t Identity(std::uint32_t)const override{throw std::logic_error("foreign task");}
    bool Processed(std::uint32_t)const override{throw std::logic_error("foreign task");}
    void Prepare(std::uint32_t)override{throw std::logic_error("foreign task");}
    void BeginWaiting(std::uint32_t)override{throw std::logic_error("foreign task");}
    void Update(std::uint32_t,float)override{throw std::logic_error("foreign task");}
    void Stop(std::uint32_t)override{throw std::logic_error("foreign task");}
    std::uint32_t ResultEvent(std::uint32_t)override{throw std::logic_error("foreign task");}
    void Cancel(std::uint32_t)override{throw std::logic_error("foreign task");}
};
struct Lifecycle final:ICombatDeathLifecycle {
    std::uint32_t actor{},cause{},calls{};
    void BecomeDead(std::uint32_t a,std::uint32_t c)override{actor=a;cause=c;++calls;}
};
}
// Both actors must be registered; the victim must already have health state 3.
void TestCombatQuickDead(ChapterCombatSystemOwner& system,CombatActorRegistry& registry,
                         CombatSkillSystemOwner& skills,CombatSkillExecution& execution,
                         CombatActorActionEvents& actions,std::uint32_t victim,std::uint32_t cause){
    CombatActorStateQueries states(execution);EmptyDomain empty;CombatTaskQueue queue(registry,skills,empty);Lifecycle lifecycle;
    auto& memory=system.Memory();const auto parent=memory.Allocate(52u);
    system.WriteByte(system.Token()+516u,1u);
    constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    memory.WriteDword(parent+44u,base+cause*stride);memory.WriteDword(parent+48u,base+victim*stride);
    {
        CombatDeadTaskDomain deaths(system,registry,execution,actions,states,queue,lifecycle);
        std::uint32_t task{};
        try {
            task=deaths.CreateWoundedSuccessor(parent,true);
            if(!task || !deaths.Owns(task) || deaths.Identity(task)!=victim)throw std::logic_error("QuickDead factory identity");
            (void)queue.Register(task);
            for(unsigned i=0;i<32 && queue.Count();++i)queue.Update(0.1f);
            if(queue.Count() || deaths.Owns(task) || lifecycle.calls!=1 || lifecycle.actor!=victim || lifecycle.cause!=cause)
                throw std::logic_error("QuickDead did not execute and retire");
            task=deaths.Create(victim,victim);
            if(!task || !deaths.Owns(task) || deaths.Identity(task)!=victim)
                throw std::logic_error("turn QuickDead self identity");
            bool foreign_rejected=false;
            try{deaths.PublishTurnDeath(cause,task);}catch(const std::invalid_argument&){foreign_rejected=true;}
            if(!foreign_rejected || !deaths.Owns(task) || queue.Count())
                throw std::logic_error("turn QuickDead accepted a foreign owner");
            deaths.PublishTurnDeath(victim,task);
            if(!queue.Contains(task) || lifecycle.calls!=1)
                throw std::logic_error("turn QuickDead must defer retirement through the action queue");
            for(unsigned i=0;i<32 && queue.Count();++i)queue.Update(.1f);
            if(queue.Count() || deaths.Owns(task) || lifecycle.calls!=2 || lifecycle.actor!=victim || lifecycle.cause!=victim)
                throw std::logic_error("turn QuickDead self cause did not execute and retire");
            deaths.Close();deaths.Close();
            bool rejected=false;try{(void)deaths.CreateWoundedSuccessor(parent,true);}catch(const std::logic_error&){rejected=true;}
            if(!rejected)throw std::logic_error("closed death domain accepted a new task");
        } catch(...) {queue.Clear();if(task && deaths.Owns(task))deaths.Cancel(task);(void)memory.Free(parent);throw;}
    }
    (void)memory.Free(parent);
}
// Uses the original actor and EFF6 resources with an observing actor544 service.
void TestCombatActiveDead(ChapterCombatSystemOwner& system,CombatActorRegistry& registry,
                          CombatSkillSystemOwner& skills,CombatSkillExecution& execution,
                          CombatActorActionEvents& actions,EffectPlayback& effects,
                          std::uint32_t victim,std::uint32_t cause){
    if(effects.ActiveCount())throw std::logic_error("active Dead test needs an idle effect group");
    CombatActorStateQueries states(execution);EmptyDomain empty;CombatTaskQueue queue(registry,skills,empty);Lifecycle lifecycle;
    auto& memory=system.Memory();const auto parent=memory.Allocate(52u);
    constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    memory.WriteDword(parent+44u,base+victim*stride);memory.WriteDword(parent+48u,base+cause*stride);
    {
        CombatDeadTaskDomain deaths(system,registry,execution,actions,states,queue,lifecycle,&effects);
        std::uint32_t task{};
        try {
            task=deaths.CreateWoundedSuccessor(parent,false);
            if(!task || !deaths.Owns(task) || deaths.Identity(task)!=victim)throw std::logic_error("Dead factory identity");
            (void)queue.Register(task);bool effect_seen=false;
            for(unsigned i=0;i<100 && queue.Count();++i){queue.Update(0.1f);effect_seen|=effects.ActiveCount()!=0;effects.Advance(0.1f);}
            if(queue.Count() || deaths.Owns(task) || lifecycle.calls!=1 || lifecycle.actor!=victim || lifecycle.cause!=cause || !effect_seen)
                throw std::logic_error("active Dead did not execute and retire with EFF6");
        } catch(...) {queue.Clear();if(task && deaths.Owns(task))deaths.Cancel(task);effects.Clear();(void)memory.Free(parent);throw;}
    }
    registry.Monster(victim).ModelBinding().SceneModel().SetMaterialColor(0xffffffffu);
    effects.Clear();(void)memory.Free(parent);
}
}
