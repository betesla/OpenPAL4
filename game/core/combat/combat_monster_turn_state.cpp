#include "core/combat/combat_monster_turn_state.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include <stdexcept>
namespace pal4::portable {
struct CombatMonsterTurnState::Impl {
    static constexpr std::uint32_t queue=0x90000u,childOffset=0x800u;
    CombatActorRegistry& actors;CombatSystemManagerEvents& manager;CombatActorStartMotion& motion;
    CombatSkillExecution& skills;CombatDeathStateReset& reset;CombatTurnDeathBindings death;
    std::uint32_t actor{},image{};
    Impl(CombatActorRegistry& a,CombatSystemManagerEvents& m,CombatActorStartMotion& x,
         CombatSkillExecution& s,CombatDeathStateReset& r,CombatTurnDeathBindings d)
        :actors(a),manager(m),motion(x),skills(s),reset(r),death(d){
        if(bool(death.events)!=bool(death.tasks))throw std::invalid_argument("incomplete turn death owners");
    }
    void Actor(std::uint32_t value)const{if(!actor || value!=image)throw std::invalid_argument("foreign Monster turn actor");}
    CombatMonsterModel& Monster(){if(!actor)throw std::logic_error("Monster turn state is idle");return actors.Monster(actor);}
};
CombatMonsterTurnState::CombatMonsterTurnState(CombatActorRegistry& a,CombatSystemManagerEvents& m,
    CombatActorStartMotion& x,CombatSkillExecution& s,CombatDeathStateReset& r,CombatTurnDeathBindings d)
    :impl_(std::make_unique<Impl>(a,m,x,s,r,d)){}
CombatMonsterTurnState::~CombatMonsterTurnState()=default;
void CombatMonsterTurnState::Begin(std::uint32_t actor,std::uint32_t image){auto& p=*impl_;
    if(p.actor || p.actors.Kind(actor)!=CombatActorKind::monster || p.motion.ActorImage(actor)!=image)throw std::invalid_argument("Monster turn state binding");
    auto& monster=p.actors.Monster(actor);auto& property=p.skills.Property(actor);
    if(!monster.Skills().Empty() || !property.HasOnlyBase() || monster.ActorState().current[80u]!=0u)throw std::logic_error("Monster turn requires bound nonempty skill or status handling");
    p.actor=actor;p.image=image;
}
void CombatMonsterTurnState::End()noexcept{impl_->actor=impl_->image=0;}
std::uint32_t CombatMonsterTurnState::ReadWord(std::uint32_t a){auto& p=*impl_;
    if(a==p.image+832u)return p.manager.TurnCount(p.actor);
    if(a==p.image+800u)return p.skills.Property(p.actor).PropertyRoot();
    if(a==p.image+808u)return p.Monster().OwnsModelChild()?p.image+Impl::childOffset:0u;
    throw std::out_of_range("Monster turn state word");
}
void CombatMonsterTurnState::WriteWord(std::uint32_t a,std::uint32_t v){auto& p=*impl_;
    if(a==p.image+832u)p.manager.SetTurnCount(p.actor,v);
    else if(a==p.image+708u)p.Monster().SetTurnValue(0u,v);
    else if(a==p.image+712u)p.Monster().SetTurnValue(1u,v);
    else throw std::out_of_range("Monster turn state word");
}
void CombatMonsterTurnState::SetStateZero(std::uint32_t a){impl_->Actor(a);impl_->reset.ResetTurnProperty(impl_->actor);}
void CombatMonsterTurnState::CountScriptProperties(std::uint32_t root,std::uint32_t a){auto& p=*impl_;p.Actor(a);auto& chain=p.skills.Property(p.actor);if(root!=chain.PropertyRoot())throw std::invalid_argument("Monster turn property root");chain.BroadcastTurn();}
void CombatMonsterTurnState::InvokeActorSlot260(std::uint32_t a,std::uint32_t trigger,std::uint32_t target){auto& p=*impl_;p.Actor(a);p.Actor(target);if(trigger!=6u)throw std::invalid_argument("Monster turn skill trigger");p.skills.ProcessActorSkillBatch(p.actor,trigger,p.actor);}
void CombatMonsterTurnState::ProcessDynamicList(std::uint32_t a,std::uint32_t elapsed){auto& p=*impl_;p.Actor(a);if(elapsed!=1u || !p.Monster().Skills().Empty())throw std::logic_error("Monster dynamic skill update is not bound");}
bool CombatMonsterTurnState::ObjectCheckState3(std::uint32_t a){auto& p=*impl_;p.Actor(a);return p.skills.Property(p.actor).Query268()==3u;}
void CombatMonsterTurnState::HandleEvent14(std::uint32_t a,std::uint32_t state,std::uint32_t notify){
    auto& p=*impl_;p.Actor(a);
    if(state!=3u || notify!=1u)throw std::invalid_argument("invalid turn death state event");
    if(!p.death.events)throw std::logic_error("Monster turn death state is not bound");
    p.death.events->SetState(p.actor,state,true);
}
std::uint32_t CombatMonsterTurnState::ScriptCombatDead(std::uint32_t a){
    auto& p=*impl_;p.Actor(a);
    if(!p.death.tasks)throw std::logic_error("Monster turn death task is not bound");
    return p.death.tasks->Create(p.actor,p.actor);
}
void CombatMonsterTurnState::RegisterActorEvent(std::uint32_t task){
    auto& p=*impl_;
    if(!p.actor || !p.death.tasks)throw std::logic_error("Monster turn death queue is not bound");
    p.death.tasks->PublishTurnDeath(p.actor,task);
}
std::uint32_t CombatMonsterTurnState::InvokeActorSlot152(std::uint32_t a){auto& p=*impl_;p.Actor(a);return p.skills.Property(p.actor).Query252();}
std::uint32_t CombatMonsterTurnState::CombatActorDataPtr(){if(!impl_->actor)throw std::logic_error("Monster turn state is idle");return Impl::queue;}
std::uint32_t CombatMonsterTurnState::InvokeChildSlot(std::uint32_t,std::uint32_t,std::uint32_t){throw std::logic_error("Monster turn child slot is not used");}
std::uint32_t CombatMonsterTurnState::SetAlpha(std::uint32_t child,float alpha,std::uint32_t queue){auto& p=*impl_;if(!p.actor || child!=p.image+Impl::childOffset || queue!=Impl::queue)throw std::invalid_argument("Monster turn alpha owner");p.Monster().ModelBinding().SceneModel().ResetAlphaAndQueue(alpha);return 0u;}
}
