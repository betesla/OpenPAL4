#include "core/combat/combat_magic_action_child.h"
#include "core/combat/combat_magic_action_effects.h"
#include "core/combat/combat_magic_actor_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_message_action_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/magic_action_task.h"
#include "core/combat/stunt_action_task.h"
#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
bool SameAnimation(std::string_view a,std::string_view b){return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](unsigned char x,unsigned char y){return std::tolower(x)==std::tolower(y);});}
bool TraceMagic(){static const bool enabled=std::getenv("PAL4_TRACE_COMBAT_MAGIC")!=nullptr;return enabled;}
}
struct CombatMagicActionChild::Impl final:pal4::IMagicActionTaskRuntime,pal4::IStuntActionFrameRuntime,
    pal4::IStuntActionActorEventRuntime,pal4::IEventSubscriptionRuntime,ICombatMessageActionServices {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    ObjectMemory& memory;CombatActorRegistry& actors;CombatSkillSystemOwner& system;CombatSkillExecution& skills;
    CombatMagicActorEvents& events;CombatPlayerStateEvents& player_events;CombatMonsterStateEvents& monster_events;
    ICombatNormalAttackActorServices& state;ICombatReactionTasks& reactions;CombatActorEffectOwner& attachments;
    CombatActorStartMotion& motion;EffectPlayback& playback;CombatMessageActionOwner& messages;CombatEffectMessageOwner& effect_messages;
    pal4::NativeScriptEventRouter& router;CombatNormalAttackProbability& probability;CombatStageEntry& stage;const CombatFormulaCatalog& formulas;float& frame_scale;
    const std::uint32_t child,record,source,target;const CombatCastMagicRecord data;std::string animation,resource,hook;
    ResetPlayerModel reset_player;ImpactObserver observe_impact;CombatActorStateQueries queries;CombatCastMagicEffect effect;
    std::unique_ptr<CombatMagicActionEffects> action_effects;std::unique_ptr<CombatAnimationCommandOwner> commands;
    std::map<std::uint32_t,std::uint32_t> subscriptions;const CombatStatEventRecord* incoming{};std::uint32_t incoming_token{};bool started{},message_started{};
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !actors.Contains(id))throw std::invalid_argument("Magic child actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t a)const{if(a<=base || (a-base)%stride)throw std::invalid_argument("Magic child actor address");const auto id=(a-base)/stride;(void)actors.Kind(id);return id;}
    std::vector<std::uint32_t> SameStage(std::uint32_t id){return actors.Kind(id)==CombatActorKind::player?stage.PlayerStage():stage.Stage();}
    CombatCastMagicServices Services(){CombatCastMagicServices s;
        s.notify_cast=[this](auto a,auto id,auto t){if(id!=data.id)throw std::invalid_argument("Magic record identity");events.Cast(a,t,record);};
        s.change_stat=[this](auto a,auto field,auto delta){if(actors.Kind(a)==CombatActorKind::player)return actors.Player(a).AddCurrentStat(field,delta);const auto old=std::bit_cast<std::uint32_t>(actors.Monster(a).CurrentStat(field));return actors.Monster(a).SetCurrentStat(field,std::bit_cast<std::int32_t>(old+std::bit_cast<std::uint32_t>(delta)));};
        s.formula=[this](auto index){return formulas.FloatAt(static_cast<std::int32_t>(index));};
        s.same_stage=[this](auto a){return SameStage(a);};s.eligible=[this](auto a){return queries.SecondaryState(a)!=3u;};
        s.allows_magic=[this](auto a){
            const bool allows=skills.Property(a).AllowsDamage(3);
            if(TraceMagic())std::clog<<"combat-magic target-gate spell="<<data.id<<" source="<<source<<" target="<<a<<" allowed="<<allows<<'\n';
            return allows;
        };
        s.check_dodge=[this](auto a,auto b,auto extra){
            const bool passes=probability.CheckDodge(a,b,extra);
            if(TraceMagic())std::clog<<"combat-magic dodge-gate spell="<<data.id<<" source="<<a<<" target="<<b<<" passed="<<passes<<" extra="<<extra<<'\n';
            return passes;
        };
        s.actor_call=[this](auto a,auto slot,auto first,auto second)->int{
            if(slot==512u){events.Missed(a,first);return 0;}
            if(slot==488u){events.Received(a,first);return 0;}
            if(slot==264u){if(TraceMagic())std::clog<<"combat-magic skill spell="<<data.id<<" source="<<a<<" target="<<second<<" skill="<<first<<'\n';skills.TriggerSkillForTarget(a,first,second);if(observe_impact)observe_impact(a,first,second);return 0;}
            if(slot==260u){skills.ProcessActorSkillBatch(a,first,second);return 0;}
            if(slot==396u){motion.Update(a,first);return 0;}
            if(slot==136u)return static_cast<int>(skills.Property(a).Query236());
            if(slot==144u)return static_cast<int>(state.PrimaryMotionState(a));
            if(slot==340u)return reactions.RegisterWounded(a,first);
            throw std::invalid_argument("Magic actor callback slot");};return s;}
    Impl(ObjectMemory& m,CombatActorRegistry& a,CombatSkillSystemOwner& y,CombatSkillExecution& x,CombatMagicActorEvents& e,
        CombatPlayerStateEvents& pe,CombatMonsterStateEvents& me,ICombatNormalAttackActorServices& st,ICombatReactionTasks& re,
        CombatActorEffectOwner& at,CombatActorStartMotion& mo,EffectPlayback& fx,CombatMessageActionOwner& msg,CombatEffectMessageOwner& em,
        pal4::NativeScriptEventRouter& rt,CombatNormalAttackProbability& pr,CombatStageEntry& sg,const CombatFormulaCatalog& fc,float& scale,
        std::uint32_t c,std::uint32_t r,CombatCastMagicRecord d,std::uint32_t s,std::uint32_t t,std::string anim,std::string ef,std::string bind,ResetPlayerModel reset,ImpactObserver observe)
        :memory(m),actors(a),system(y),skills(x),events(e),player_events(pe),monster_events(me),state(st),reactions(re),attachments(at),motion(mo),playback(fx),messages(msg),effect_messages(em),router(rt),probability(pr),stage(sg),formulas(fc),frame_scale(scale),child(c),record(r),source(s),target(t),data(d),animation(std::move(anim)),resource(std::move(ef)),hook(std::move(bind)),reset_player(std::move(reset)),observe_impact(std::move(observe)),queries(x),effect(a,Services()){
        if(!child || !record || data.target_kind<1u || data.target_kind>4u || animation.empty() ||
           (actors.Kind(source)==CombatActorKind::player && !reset_player) || memory.ReadDword(child+60u)!=Address(source) || memory.ReadDword(child+320u)!=Address(target) || memory.ReadDword(child+324u)!=record)
            throw std::invalid_argument("invalid MagicAction child binding");
        effect.Begin(data,source,target);effect.BindEmbedded(child+256u,record,memory);
        action_effects=std::make_unique<CombatMagicActionEffects>(memory,actors,attachments,playback,effect_messages,router,effect.EmbeddedRuntime(),child,record,data.target_kind,resource,hook,
            [this](auto id){return state.ReadyForAction(id);},[this]{(void)system.SkillSystemAddress();},[this](auto a){return ReadWord(a);},[this](auto e){return EventActor(e);},[this](auto id){return motion.ActorImage(id);},[this](auto id){return SameStage(id);});
    }
    ~Impl(){if(started || message_started || !subscriptions.empty())std::terminate();action_effects.reset();effect.Close();}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(incoming && a>=incoming_token+4u && a<=incoming_token+12u && (a-incoming_token)%4u==0u){if(a==incoming_token+4u)return incoming->index;return std::bit_cast<std::uint32_t>(a==incoming_token+8u?incoming->previous:incoming->requested);}
        switch(a){case 0x8b8b64u:return router.Key("effect_end");case 0x8b6310u:return router.Key("re_attr_int_ext_changed");case 0x8b5fbcu:return router.Key("me_attr_int_ext_changed");case 0x8b631cu:return router.Key("re_state_changed");case 0x8b5fc8u:return router.Key("me_state_changed");default:return memory.ReadDword(a);}}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    ActorPlayback& Playback(std::uint32_t a)override{return actors.Kind(a)==CombatActorKind::player?actors.Player(a).Cache().Current().playback:actors.Monster(a).Playback();}
    std::string_view TaskAnimationName(std::uint32_t,std::uint32_t)override{return animation;}
    std::string_view ActorAnimationName(std::uint32_t a)override{const auto current=Playback(Id(a)).Action();return SameAnimation(current,animation)?std::string_view(animation):current;}
    bool ActorAnimationFlag(std::uint32_t a)override{return Playback(Id(a)).Completed();}
    void ActorSetState(std::uint32_t a,std::uint32_t value)override{(void)state.SetPrimaryMotionState(Id(a),value);}
    bool IsActionPending(std::uint32_t a)override{if(a!=child || !message_started)throw std::logic_error("Magic message inactive");return messages.Complete(a);}
    void StartAction(std::uint32_t a)override{if(a!=child)throw std::invalid_argument("Magic message child");(void)messages.Start(child,source,Address(source),animation,*this);message_started=true;}
    void StopAction(std::uint32_t a,std::uint32_t context)override{if(a!=child || !message_started)throw std::invalid_argument("Magic stop child");messages.Stop(a,context);message_started=false;}
    void DestroyCastTask(std::uint32_t)override{throw std::logic_error("Magic image belongs to GOM owner");}
    void DestroyBase(std::uint32_t)override{throw std::logic_error("Magic image belongs to GOM owner");}
    void ProcessAttack(std::uint32_t a)override{
        if(TraceMagic())std::clog<<"combat-magic animation-atk spell="<<data.id<<" source="<<source<<" target="<<target<<" effect="<<resource<<'\n';
        pal4::MagicActionTask::ProcessInternal(a,action_effects->Runtime(),effect.EmbeddedRuntime());
    }
    void ProcessAnimationCommand(std::uint32_t a,std::string_view name)override{if(!commands)throw std::logic_error("Magic animation commands inactive");commands->Process(a,name);}
    int CleanupCommand(std::string_view)override{return 0;}
    std::uint32_t EventActor(std::uint32_t e)override{if(!incoming || e!=incoming_token)throw std::invalid_argument("foreign Magic actor event");return Address(incoming->actor);}
    std::uint32_t CallActor(std::uint32_t a,std::uint32_t slot,std::uint32_t arg)override{
        const auto id=Id(a);
        if(slot==52u)return std::bit_cast<std::uint32_t>(actors.Kind(id)==CombatActorKind::player?actors.Player(id).CurrentStat(arg):actors.Monster(id).CurrentStat(arg));
        if(slot==136u)return skills.Property(id).Query236();
        if(slot==144u)return state.PrimaryMotionState(id);
        if(slot==340u)return reactions.RegisterWounded(id,Id(arg));
        throw std::invalid_argument("Magic actor event slot");
    }
    bool TryClearOwnedSlots(std::uint32_t owner,std::uint32_t first,std::uint32_t count)override{if(owner!=child || first!=216u || count!=5u)throw std::invalid_argument("Magic subscription range");for(std::uint32_t i=0;i<count;++i){const auto slot=child+first+8u*i,token=memory.ReadDword(slot);if(token){if(!subscriptions.contains(token))throw std::logic_error("foreign Magic subscription");(void)router.Unsubscribe(token);subscriptions.erase(token);}memory.WriteDword(slot,0u);memory.WriteDword(slot+4u,0u);}return true;}
    std::uint32_t EventKey(std::string_view name)override{return router.Key(name);}
    std::uint32_t EventRouter()override{return 1u;}
    std::uint32_t Register(std::uint32_t r,std::uint32_t mode,std::uint32_t key,std::uint32_t owner,std::uint32_t callback)override{
        if(r!=1u || mode!=2u || owner!=child)throw std::invalid_argument("Magic event subscription");
        const auto token=router.Subscribe(key,mode,[this,callback](std::uint32_t event){
            if(callback==0x559fd0u)return;
            const CombatStatEventRecord* value=nullptr;if(player_events.OwnsCurrentPayload(event))value=&player_events.Record(event);else if(monster_events.OwnsCurrentPayload(event))value=&monster_events.Record(event);else return;
            const auto* previous=incoming;const auto previous_token=incoming_token;incoming=value;incoming_token=event;
            struct Restore{Impl& p;const CombatStatEventRecord* record;std::uint32_t token;~Restore(){p.incoming=record;p.incoming_token=token;}} restore{*this,previous,previous_token};
            if(callback==0x55cab0u)(void)pal4::StuntActionTask::HandleActorEvent(child,event,*this);
            else if(callback==0x55a100u)(void)pal4::MagicActionTask::HandleCombatEvent(child,event,action_effects->Runtime(),effect.EmbeddedRuntime());
            else throw std::logic_error("foreign Magic event callback");});
        try{subscriptions.emplace(token,key);}catch(...){(void)router.Unsubscribe(token);throw;}return token;
    }
    std::uint32_t FindEventGroup(std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic uses router tokens");}
    void ReleaseOwnedSlot(std::uint32_t)override{throw std::logic_error("Magic uses router tokens");}
    void FreeNode(std::uint32_t)override{throw std::logic_error("Magic uses router tokens");}
    void BeginEffects(std::uint32_t a)override{if(a!=child || commands)throw std::logic_error("Magic effects already active");commands=std::make_unique<CombatAnimationCommandOwner>(memory,actors,playback,frame_scale,child,CombatAnimationTaskKind::message);}
    void ReleaseEffects(std::uint32_t a)override{if(a!=child || !commands)throw std::logic_error("Magic effects inactive");commands->ReleaseTask(a);commands.reset();}
    bool OwnsEffectEvent(std::uint32_t e)const override{return effect_messages.OwnsEffectEvent(e);}
    std::uint8_t PlayAction(std::uint32_t a,std::uint32_t actor,std::string_view text)override{if(a!=child || actor!=source || text!=animation)throw std::invalid_argument("Magic action animation");const auto touch=[this]{(void)system.SkillSystemAddress();};if(actors.Kind(actor)==CombatActorKind::player)actors.Player(actor).Cache().PlayAction(text,0,touch);else actors.Monster(actor).ModelBinding().PlayAction(text,0,touch);return 1u;}
    bool AnimationComplete(std::uint32_t a,std::uint32_t actor,std::string_view text)override{if(a!=child || actor!=source || text!=animation)throw std::invalid_argument("Magic animation identity");auto& p=Playback(actor);return !SameAnimation(p.Action(),text) || p.Completed();}
    bool EffectSlotActive(std::uint32_t slot)override{return commands->SlotActive(slot);}
    void HandleEffectEvent(std::uint32_t slot,std::uint32_t,bool active)override{if(active)throw std::invalid_argument("unexpected Magic effect activation");commands->ReleaseSlot(slot);}
    std::uint32_t ProcessCommand(std::uint32_t a,std::string_view name)override{if(a!=child)throw std::invalid_argument("Magic command child");return static_cast<std::uint32_t>(pal4::MagicActionTask::ProcessCommand(a,name,*this));}
    std::uint32_t ProcessEffectMessage(std::uint32_t a,std::uint32_t id,std::uint32_t group,std::uint32_t payload)override{if(a!=child)throw std::invalid_argument("Magic effect message child");const auto text=memory.ReadDword(payload+4u),length=memory.ReadDword(payload+8u);std::string name;name.reserve(length);for(std::uint32_t i=0;i<length;++i)name.push_back(static_cast<char>(memory.ReadByte(text+i)));(void)action_effects->AttachedEffectMessage({id,group},name);return 0u;}
};
CombatMagicActionChild::CombatMagicActionChild(ObjectMemory& m,CombatActorRegistry& a,CombatSkillSystemOwner& y,CombatSkillExecution& x,CombatMagicActorEvents& e,CombatPlayerStateEvents& pe,CombatMonsterStateEvents& me,ICombatNormalAttackActorServices& st,ICombatReactionTasks& re,CombatActorEffectOwner& at,CombatActorStartMotion& mo,EffectPlayback& fx,CombatMessageActionOwner& msg,CombatEffectMessageOwner& em,pal4::NativeScriptEventRouter& rt,CombatNormalAttackProbability& pr,CombatStageEntry& sg,const CombatFormulaCatalog& fc,float& scale,std::uint32_t child,std::uint32_t record,CombatCastMagicRecord d,std::uint32_t source,std::uint32_t target,std::string anim,std::string effect,std::string hook,ResetPlayerModel reset,ImpactObserver observe)
    :impl_(std::make_unique<Impl>(m,a,y,x,e,pe,me,st,re,at,mo,fx,msg,em,rt,pr,sg,fc,scale,child,record,d,source,target,std::move(anim),std::move(effect),std::move(hook),std::move(reset),std::move(observe))){}
CombatMagicActionChild::~CombatMagicActionChild()=default;
void CombatMagicActionChild::Start(){auto& p=*impl_;if(p.started)throw std::logic_error("Magic child already started");try{(void)p.effect.StartAction(p.child,p,p);p.started=true;}catch(...){if(p.message_started){p.messages.Stop(p.child,0u);p.message_started=false;}(void)p.TryClearOwnedSlots(p.child,216u,5u);throw;}}
bool CombatMagicActionChild::Complete(){auto& p=*impl_;if(!p.started)throw std::logic_error("Magic child not started");return pal4::StuntActionTask::CheckStatus(p.child,p);}
void CombatMagicActionChild::Tick(){auto& p=*impl_;if(!p.started)throw std::logic_error("Magic child not started");(void)pal4::StuntActionTask::UpdateActorState(p.child,p);}
void CombatMagicActionChild::SyncAttachments(){if(impl_->commands)impl_->commands->SyncAttachments();}
void CombatMagicActionChild::Stop(){auto& p=*impl_;if(!p.started)throw std::logic_error("Magic child not started");(void)pal4::MagicActionTask::Stop(p.child,0u,p,p);p.started=false;}
}
