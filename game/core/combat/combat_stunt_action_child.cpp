#include "core/combat/combat_stunt_action_child.h"
#include "core/combat/combat_action_animation.h"
#include "core/combat/combat_stunt_action_effects.h"
#include "core/combat/combat_stunt_actor_events.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_message_action_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/inventory/inventory.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/stunt_action_task.h"
#include <array>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct CombatStuntActionChild::Impl final:pal4::IStuntActionTaskRuntime,pal4::IEventSubscriptionRuntime,
    ICombatMessageActionServices,pal4::IStuntActionActorEventRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    ObjectMemory& memory;CombatActorRegistry& actors;CombatSkillSystemOwner& system;CombatSkillExecution& skills;
    CombatActorActionEvents& actions;CombatStuntActorEvents& events;CombatPlayerStateEvents& player_events;
    CombatMonsterStateEvents& monster_events;ICombatNormalAttackActorServices& state;ICombatReactionTasks& reactions;
    CombatActorEffectOwner& attachments;CombatActorStartMotion& motion;EffectPlayback& playback;CombatMessageActionOwner& messages;
    CombatEffectMessageOwner& effect_messages;pal4::NativeScriptEventRouter& router;float& frame_scale;
    const std::uint32_t child,record,source,target;const CombatStuntEffectRecord data;std::string animation,resource,hook;
    ResetPlayerModel reset_player;ImpactObserver observe_impact;CombatStuntGroupTargets group;
    CombatStuntEffect effect;std::unique_ptr<CombatStuntActionEffects> action_effects;
    std::unique_ptr<CombatAnimationCommandOwner> commands;std::map<std::uint32_t,std::uint32_t> subscriptions;
    const CombatStatEventRecord* incoming{};std::uint32_t incoming_token{};bool started{},message_started{};
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !actors.Contains(id))throw std::invalid_argument("Stunt child actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t address)const{if(address<=base || (address-base)%stride)throw std::invalid_argument("Stunt child actor address");const auto id=(address-base)/stride;(void)actors.Kind(id);return id;}
    std::vector<std::uint32_t> SameStage(std::uint32_t actor) const {
        if(!group.stage)throw std::logic_error("group Stunt stage is unavailable");
        return actors.Kind(actor)==CombatActorKind::player?group.stage->PlayerStage():group.stage->Stage();
    }
    CombatStuntEffectServices Services(){
        CombatStuntEffectServices s;
        s.notify_stunt=[this](auto a,auto id,auto t){if(id!=data.id)throw std::invalid_argument("Stunt record identity");events.Stunt(a,t,record);};
        s.change_stat=[this](auto a,auto field,auto delta){
            if(actors.Kind(a)==CombatActorKind::player)(void)actors.Player(a).AddCurrentStat(field,delta);
            else{const auto old=std::bit_cast<std::uint32_t>(actors.Monster(a).CurrentStat(field));(void)actors.Monster(a).SetCurrentStat(field,std::bit_cast<std::int32_t>(old+std::bit_cast<std::uint32_t>(delta)));}
        };
        s.change_money=[this](auto actor,auto delta){
            if(actors.Kind(actor)!=CombatActorKind::player)return;
            if(!group.inventory)throw std::logic_error("player Stunt inventory is unavailable");
            (void)group.inventory->AdjustMoney(delta);
        };
        s.change_item=[this](auto actor,auto id,auto delta)->std::uint32_t{
            if(actors.Kind(actor)!=CombatActorKind::player)return 0u;
            if(!group.inventory)throw std::logic_error("player Stunt inventory is unavailable");
            group.inventory->Add(id,delta);
            return group.inventory->Count(id);
        };
        s.group_scale=[this]{return group.formulas->FloatAt(26u);};
        s.same_stage=[this](auto actor){return SameStage(actor);};
        s.eligible=[this](auto actor){return group.states->SecondaryState(actor)!=3u;};
        s.allows_action=[this](auto a,auto mode){return skills.Property(a).AllowsDamage(static_cast<std::int32_t>(mode));};
        s.ready=[this](auto a){return state.ReadyForAction(a);};
        s.notify_hit=[this](auto t,auto a,auto id){if(id!=data.id)throw std::invalid_argument("Stunt hit record identity");events.Received(t,a);};
        s.trigger_skill=[this](auto a,auto id,auto t){skills.TriggerSkillForTarget(a,id,t);if(observe_impact)observe_impact(a,id,t);};
        s.set_state12=[this](auto t,auto a){skills.ProcessActorSkillBatch(t,12u,a);return 0u;};
        s.set_state_one=[this](auto actor){motion.Update(actor,1u);return 0u;};
        return s;
    }
    Impl(ObjectMemory& m,CombatActorRegistry& a,CombatSkillSystemOwner& y,CombatSkillExecution& x,CombatActorActionEvents& ac,
         CombatStuntActorEvents& e,CombatPlayerStateEvents& pe,CombatMonsterStateEvents& me,ICombatNormalAttackActorServices& st,
         ICombatReactionTasks& re,CombatActorEffectOwner& at,CombatActorStartMotion& mo,EffectPlayback& fx,CombatMessageActionOwner& msg,
         CombatEffectMessageOwner& em,pal4::NativeScriptEventRouter& rt,float& scale,std::uint32_t c,std::uint32_t r,
         CombatStuntEffectRecord d,std::uint32_t s,std::uint32_t t,std::string anim,std::string ef,std::string bind,ResetPlayerModel reset,ImpactObserver observe,CombatStuntGroupTargets targets)
        :memory(m),actors(a),system(y),skills(x),actions(ac),events(e),player_events(pe),monster_events(me),state(st),reactions(re),
         attachments(at),motion(mo),playback(fx),messages(msg),effect_messages(em),router(rt),frame_scale(scale),child(c),record(r),source(s),target(t),
         data(d),animation(std::move(anim)),resource(std::move(ef)),hook(std::move(bind)),reset_player(std::move(reset)),observe_impact(std::move(observe)),group(targets),effect(a,Services()){
        const bool supported_group=(data.target_kind==3u || data.target_kind==4u) && group.stage && group.formulas && group.states;
        if(!child || !record || data.target_kind>5u || ((data.target_kind==3u || data.target_kind==4u) && !supported_group) || animation.empty() ||
           (actors.Kind(source)==CombatActorKind::player && !reset_player) ||
           memory.ReadDword(child+60u)!=Address(source) || memory.ReadDword(child+320u)!=Address(target) || memory.ReadDword(child+324u)!=record)
            throw std::invalid_argument("invalid StuntAction child binding");
        effect.Begin(data,source,target);effect.BindEmbedded(child+256u,record);
        action_effects=std::make_unique<CombatStuntActionEffects>(memory,actors,attachments,playback,effect_messages,router,effect.EmbeddedRuntime(),child,record,data.target_kind,resource,hook,
            [this](auto id){return state.ReadyForAction(id);},[this]{(void)system.SkillSystemAddress();},
            [this](auto a){return ReadWord(a);},[this](auto e){return EventActor(e);},
            [this](auto a,auto s,auto v){return CallActor(a,s,v);},
            [this](auto actor){return motion.ActorImage(actor);},
            [this](auto actor){return SameStage(actor);});
    }
    ~Impl(){if(started || message_started || !subscriptions.empty())std::terminate();action_effects.reset();effect.Close();}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(incoming && a>=incoming_token+4u && a<=incoming_token+12u && (a-incoming_token)%4u==0u){
            if(a==incoming_token+4u)return incoming->index;
            return std::bit_cast<std::uint32_t>(a==incoming_token+8u?incoming->previous:incoming->requested);
        }
        switch(a){case 0x8b8b64u:return router.Key("effect_end");case 0x8b6310u:return router.Key("re_attr_int_ext_changed");case 0x8b5fbcu:return router.Key("me_attr_int_ext_changed");case 0x8b631cu:return router.Key("re_state_changed");case 0x8b5fc8u:return router.Key("me_state_changed");default:return memory.ReadDword(a);}
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    std::string_view TaskAnimationName(std::uint32_t,std::uint32_t)override{return animation;}
    std::string_view ActorAnimationName(std::uint32_t a)override{return CombatActionAnimationName(Playback(Id(a)).Action(),animation);}
    bool ActorAnimationFlag(std::uint32_t a)override{return Playback(Id(a)).Completed();}
    void ActorSetState(std::uint32_t a,std::uint32_t value)override{(void)state.SetPrimaryMotionState(Id(a),value);}
    void ActorReset(std::uint32_t a)override{const auto id=Id(a);if(actors.Kind(id)==CombatActorKind::player){if(!reset_player)throw std::logic_error("Player Stunt model restoration is not bound");reset_player(id);}}
    void StartAction(std::uint32_t a)override{
        if(a!=child)throw std::invalid_argument("Stunt message child");
        const bool player=actors.Kind(source)==CombatActorKind::player;
        if(player)actors.Player(source).Cache().PrepareStunt(animation);
        try{(void)messages.Start(child,source,Address(source),animation,*this);message_started=true;}
        catch(...){if(player)reset_player(source);throw;}
    }
    std::uint8_t StopAction(std::uint32_t a,std::uint32_t context)override{if(a!=child || !message_started)throw std::invalid_argument("Stunt stop child");messages.Stop(a,context);message_started=false;return 0;}
    bool IsActionPending(std::uint32_t a)override{if(a!=child || !message_started)throw std::logic_error("Stunt message inactive");return messages.Complete(a);}
    void DestroyEmbedded(std::uint32_t)override{throw std::logic_error("Stunt image belongs to GOM owner");}
    void DestroyBase(std::uint32_t)override{throw std::logic_error("Stunt image belongs to GOM owner");}
    void ProcessAnimationCommand(std::uint32_t a,std::string_view name)override{
        if(!commands)throw std::logic_error("Stunt animation commands inactive");
        static const bool trace=std::getenv("PAL4_TRACE_COMBAT_STUNT")!=nullptr;
        if(trace)std::clog<<"combat stunt animation actor="<<source<<" record="<<data.id<<" animation="<<animation<<" command="<<name<<'\n';
        commands->Process(a,name);
    }
    int CleanupCommand(std::string_view)override{return 0;}
    bool TryClearOwnedSlots(std::uint32_t owner,std::uint32_t first,std::uint32_t count)override{
        if(owner!=child || first!=216u || count!=5u)throw std::invalid_argument("Stunt subscription range");
        for(std::uint32_t i=0;i<count;++i){const auto slot=child+first+8u*i,token=memory.ReadDword(slot);if(token){if(!subscriptions.contains(token))throw std::logic_error("foreign Stunt subscription");(void)router.Unsubscribe(token);subscriptions.erase(token);}memory.WriteDword(slot,0u);memory.WriteDword(slot+4u,0u);}return true;
    }
    std::uint32_t EventKey(std::string_view name)override{return router.Key(name);}
    std::uint32_t EventRouter()override{return 1u;}
    std::uint32_t Register(std::uint32_t r,std::uint32_t mode,std::uint32_t key,std::uint32_t owner,std::uint32_t callback)override{
        if(r!=1u || mode!=2u || owner!=child)throw std::invalid_argument("Stunt event subscription");
        const auto token=router.Subscribe(key,mode,[this,callback](std::uint32_t event){
            if(callback==0x55cb00u)return; // EffectPlayback finish is delivered by CombatStuntEffectEvents.
            const CombatStatEventRecord* value=nullptr;
            if(player_events.OwnsCurrentPayload(event))value=&player_events.Record(event);
            else if(monster_events.OwnsCurrentPayload(event))value=&monster_events.Record(event);
            else return;
            const auto* previous=incoming;const auto previous_token=incoming_token;incoming=value;incoming_token=event;
            struct Restore{Impl& p;const CombatStatEventRecord* record;std::uint32_t token;~Restore(){p.incoming=record;p.incoming_token=token;}} restore{*this,previous,previous_token};
            if(callback==0x55cab0u)(void)pal4::StuntActionTask::HandleActorEvent(child,event,*this);
            else if(callback==0x55cc30u)(void)pal4::StuntActionTask::HandleCombatEvent(child,event,action_effects->Runtime(),effect.EmbeddedRuntime());
            else throw std::logic_error("foreign Stunt event callback");
        });
        try{subscriptions.emplace(token,key);}catch(...){(void)router.Unsubscribe(token);throw;}return token;
    }
    std::uint32_t FindEventGroup(std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt uses router tokens");}
    void ReleaseOwnedSlot(std::uint32_t)override{throw std::logic_error("Stunt uses router tokens");}
    void FreeNode(std::uint32_t)override{throw std::logic_error("Stunt uses router tokens");}
    std::uint32_t EventActor(std::uint32_t e)override{if(!incoming || e!=incoming_token)throw std::invalid_argument("foreign Stunt actor event");return Address(incoming->actor);}
    std::uint32_t CallActor(std::uint32_t a,std::uint32_t slot,std::uint32_t arg)override{
        const auto id=Id(a);
        if(slot==52u)return std::bit_cast<std::uint32_t>(actors.Kind(id)==CombatActorKind::player?actors.Player(id).CurrentStat(arg):actors.Monster(id).CurrentStat(arg));
        if(slot==136u)return skills.Property(id).Query236();
        if(slot==144u)return state.PrimaryMotionState(id);
        if(slot==340u)return reactions.RegisterWounded(id,Id(arg));
        throw std::invalid_argument("Stunt actor callback slot");
    }
    ActorPlayback& Playback(std::uint32_t a)override{return actors.Kind(a)==CombatActorKind::player?actors.Player(a).Cache().Current().playback:actors.Monster(a).Playback();}
    void BeginEffects(std::uint32_t a)override{if(a!=child || commands)throw std::logic_error("Stunt effects already active");commands=std::make_unique<CombatAnimationCommandOwner>(memory,actors,playback,frame_scale,child,CombatAnimationTaskKind::message);}
    void ReleaseEffects(std::uint32_t a)override{if(a!=child || !commands)throw std::logic_error("Stunt effects inactive");commands->ReleaseTask(a);commands.reset();}
    bool OwnsEffectEvent(std::uint32_t e)const override{return effect_messages.OwnsEffectEvent(e);}
    std::uint8_t PlayAction(std::uint32_t a,std::uint32_t actor,std::string_view text)override{
        if(a!=child || actor!=source || text!=animation)throw std::invalid_argument("Stunt action animation");
        const auto touch=[this]{(void)system.SkillSystemAddress();};
        if(actors.Kind(actor)==CombatActorKind::player)actors.Player(actor).Cache().PlayAction(text,0,touch);
        else actors.Monster(actor).ModelBinding().PlayAction(text,0,touch);
        if(std::getenv("PAL4_TRACE_COMBAT_STUNT"))
            std::clog<<"combat stunt start actor="<<actor<<" model="<<Playback(actor).ModelName()
                <<" record="<<data.id<<" requested="<<text<<" playing="<<Playback(actor).Action()<<" complete="<<Playback(actor).Completed()<<std::endl;
        return 1u;
    }
    bool AnimationComplete(std::uint32_t a,std::uint32_t actor,std::string_view text)override{
        if(a!=child || actor!=source || text!=animation)throw std::invalid_argument("Stunt animation identity");
        auto& playback=Playback(actor);
        return CombatActionAnimationName(playback.Action(),text)!=text || playback.Completed();
    }
    bool EffectSlotActive(std::uint32_t slot)override{return commands->SlotActive(slot);}
    void HandleEffectEvent(std::uint32_t slot,std::uint32_t,bool active)override{if(active)throw std::invalid_argument("unexpected Stunt effect activation");commands->ReleaseSlot(slot);}
    std::uint32_t ProcessCommand(std::uint32_t a,std::string_view name)override{if(a!=child)throw std::invalid_argument("Stunt command child");return static_cast<std::uint32_t>(pal4::StuntActionTask::ProcessCommand(a,name,*this,action_effects->Runtime(),effect.EmbeddedRuntime()));}
    std::uint32_t ProcessEffectMessage(std::uint32_t a,std::uint32_t id,std::uint32_t group,std::uint32_t payload)override{
        if(a!=child)throw std::invalid_argument("Stunt effect message child");
        const auto text=memory.ReadDword(payload+4u),length=memory.ReadDword(payload+8u);std::string name;name.reserve(length);for(std::uint32_t i=0;i<length;++i)name.push_back(static_cast<char>(memory.ReadByte(text+i)));
        (void)action_effects->AttachedEffectMessage({id,group},name);return 0u;
    }
};
CombatStuntActionChild::CombatStuntActionChild(ObjectMemory& m,CombatActorRegistry& a,CombatSkillSystemOwner& y,CombatSkillExecution& x,CombatActorActionEvents& ac,CombatStuntActorEvents& e,CombatPlayerStateEvents& pe,CombatMonsterStateEvents& me,ICombatNormalAttackActorServices& st,ICombatReactionTasks& re,CombatActorEffectOwner& at,CombatActorStartMotion& motion,EffectPlayback& fx,CombatMessageActionOwner& msg,CombatEffectMessageOwner& em,pal4::NativeScriptEventRouter& rt,float& scale,std::uint32_t child,std::uint32_t record,CombatStuntEffectRecord d,std::uint32_t source,std::uint32_t target,std::string anim,std::string effect,std::string hook,ResetPlayerModel reset,ImpactObserver observe,CombatStuntGroupTargets group)
    :impl_(std::make_unique<Impl>(m,a,y,x,ac,e,pe,me,st,re,at,motion,fx,msg,em,rt,scale,child,record,d,source,target,std::move(anim),std::move(effect),std::move(hook),std::move(reset),std::move(observe),group)){}
CombatStuntActionChild::~CombatStuntActionChild()=default;
void CombatStuntActionChild::Start(){auto& p=*impl_;if(p.started)throw std::logic_error("Stunt child already started");try{(void)p.effect.StartAction(p.child,p,p);p.started=true;}catch(...){if(p.message_started){p.messages.Stop(p.child,0u);p.message_started=false;}(void)p.TryClearOwnedSlots(p.child,216u,5u);throw;}}
bool CombatStuntActionChild::Complete(){auto& p=*impl_;if(!p.started)throw std::logic_error("Stunt child not started");return pal4::StuntActionTask::CheckStatus(p.child,p);}
void CombatStuntActionChild::Tick(){auto& p=*impl_;if(!p.started)throw std::logic_error("Stunt child not started");(void)pal4::StuntActionTask::UpdateActorState(p.child,p);}
void CombatStuntActionChild::SyncAttachments(){if(impl_->commands)impl_->commands->SyncAttachments();}
void CombatStuntActionChild::Stop(){auto& p=*impl_;if(!p.started)throw std::logic_error("Stunt child not started");(void)pal4::StuntActionTask::Stop(p.child,0u,p,p);p.started=false;}
}
