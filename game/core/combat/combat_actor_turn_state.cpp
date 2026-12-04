#include "core/combat/combat_actor_turn_services.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
struct CombatActorTurnState::Impl {
    static constexpr std::uint32_t queue=0x90000u,childOffset=0x800u;
    CombatActorRegistry& actors;CombatSystemManagerEvents& manager;CombatActorStartMotion& motion;
    CombatSkillExecution& skills;CombatDeathStateReset& reset;CombatTurnDeathBindings death;
    std::uint32_t actor{},image{};
    Impl(CombatActorRegistry& a,CombatSystemManagerEvents& m,CombatActorStartMotion& x,
         CombatSkillExecution& s,CombatDeathStateReset& r,CombatTurnDeathBindings d)
        :actors(a),manager(m),motion(x),skills(s),reset(r),death(d){
        if(bool(death.events)!=bool(death.tasks))throw std::invalid_argument("incomplete turn death owners");
    }
    void Actor(std::uint32_t value)const{if(!actor || value!=image)throw std::invalid_argument("foreign Combat turn state actor");}
    CombatPlayerModel& Player(){if(!actor)throw std::logic_error("Combat turn state is idle");return actors.Player(actor);}
};
CombatActorTurnState::CombatActorTurnState(CombatActorRegistry& a,CombatSystemManagerEvents& m,
    CombatActorStartMotion& x,CombatSkillExecution& s,CombatDeathStateReset& r,CombatTurnDeathBindings d)
    :impl_(std::make_unique<Impl>(a,m,x,s,r,d)){}
CombatActorTurnState::~CombatActorTurnState()=default;
void CombatActorTurnState::Begin(std::uint32_t actor,std::uint32_t image){auto& p=*impl_;
    if(p.actor || p.actors.Kind(actor)!=CombatActorKind::player || p.motion.ActorImage(actor)!=image)
        throw std::invalid_argument("Combat turn state binding");
    auto& player=p.actors.Player(actor);auto& property=p.skills.Property(actor);
    const auto& collection=player.Skills();
    if(!collection.Timed().empty())
        throw std::logic_error("Combat turn timed skill handling is not bound");
    if(std::any_of(collection.Permanent().begin(),collection.Permanent().end(),[](const auto& item){return item.tombstone;}))
        throw std::logic_error("Combat turn permanent skill cleanup is not bound");
    if(!property.HasOnlyBase())
        throw std::logic_error("Combat turn non-base status handling is not bound");
    p.actor=actor;p.image=image;
}
void CombatActorTurnState::End()noexcept{impl_->actor=impl_->image=0;}
std::uint32_t CombatActorTurnState::ReadWord(std::uint32_t a){auto& p=*impl_;
    if(a==p.image+832u)return p.manager.TurnCount(p.actor);
    if(a==p.image+800u)return p.skills.Property(p.actor).PropertyRoot();
    if(a==p.image+808u)return p.Player().HasModelChild()?p.image+Impl::childOffset:0u;
    throw std::out_of_range("Combat turn state word");
}
void CombatActorTurnState::WriteWord(std::uint32_t a,std::uint32_t value){auto& p=*impl_;
    if(a==p.image+832u)p.manager.SetTurnCount(p.actor,value);
    else if(a==p.image+708u)p.Player().SetTurnValue(0u,value);
    else if(a==p.image+712u)p.Player().SetTurnValue(1u,value);
    else throw std::out_of_range("Combat turn state word");
}
void CombatActorTurnState::SetStateZero(std::uint32_t a){impl_->Actor(a);impl_->reset.ResetTurnProperty(impl_->actor);}
void CombatActorTurnState::CountScriptProperties(std::uint32_t property,std::uint32_t a){auto& p=*impl_;p.Actor(a);
    auto& chain=p.skills.Property(p.actor);if(property!=chain.PropertyRoot())throw std::invalid_argument("Combat turn property root");chain.BroadcastTurn();}
void CombatActorTurnState::InvokeActorSlot260(std::uint32_t a,std::uint32_t trigger,std::uint32_t target){auto& p=*impl_;p.Actor(a);p.Actor(target);
    if(trigger!=6u)throw std::invalid_argument("Combat turn skill trigger");
    p.skills.ProcessActorSkillBatch(p.actor,trigger,p.actor);}
void CombatActorTurnState::ProcessDynamicList(std::uint32_t a,std::uint32_t elapsed){auto& p=*impl_;p.Actor(a);
    const auto& collection=p.Player().Skills();
    if(elapsed!=1u || !collection.Timed().empty() ||
       std::any_of(collection.Permanent().begin(),collection.Permanent().end(),[](const auto& item){return item.tombstone;}))
        throw std::logic_error("Combat turn dynamic skill update is not bound");}
bool CombatActorTurnState::ObjectCheckState3(std::uint32_t a){auto& p=*impl_;p.Actor(a);return p.skills.Property(p.actor).Query268()==3u;}
void CombatActorTurnState::HandleEvent14(std::uint32_t a,std::uint32_t state,std::uint32_t notify){
    auto& p=*impl_;p.Actor(a);
    if(state!=3u || notify!=1u)throw std::invalid_argument("invalid turn death state event");
    if(!p.death.events)throw std::logic_error("Combat turn death state is not bound");
    p.death.events->SetState(p.actor,state,true);
}
std::uint32_t CombatActorTurnState::ScriptCombatDead(std::uint32_t a){
    auto& p=*impl_;p.Actor(a);
    if(!p.death.tasks)throw std::logic_error("Combat turn death task is not bound");
    return p.death.tasks->Create(p.actor,p.actor);
}
void CombatActorTurnState::RegisterActorEvent(std::uint32_t task){
    auto& p=*impl_;
    if(!p.actor || !p.death.tasks)throw std::logic_error("Combat turn death queue is not bound");
    p.death.tasks->PublishTurnDeath(p.actor,task);
}
std::uint32_t CombatActorTurnState::InvokeActorSlot152(std::uint32_t a){auto& p=*impl_;p.Actor(a);return p.skills.Property(p.actor).Query252();}
std::uint32_t CombatActorTurnState::CombatActorDataPtr(){if(!impl_->actor)throw std::logic_error("Combat turn state is idle");return Impl::queue;}
std::uint32_t CombatActorTurnState::InvokeChildSlot(std::uint32_t,std::uint32_t,std::uint32_t){throw std::logic_error("Combat turn child slot is not used");}
std::uint32_t CombatActorTurnState::SetAlpha(std::uint32_t child,float alpha,std::uint32_t queue){auto& p=*impl_;
    if(!p.actor || child!=p.image+Impl::childOffset || queue!=Impl::queue)throw std::invalid_argument("Combat turn alpha owner");
    p.Player().Cache().CurrentSceneModel().ResetAlphaAndQueue(alpha);return 0u;
}
}
