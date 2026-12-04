#include "core/combat/combat_property_live_child.h"
#include "core/combat/combat_property_action_child.h"
#include "core/combat/combat_property_actor_events.h"
#include "core/combat/combat_property_effect_events.h"
#include "core/combat/combat_property_live_services.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/effects/effect_playback.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_message_action_owner.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include "core/effects/effect_handle.h"
#include <bit>
#include <algorithm>
#include <cctype>
#include <map>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
struct CombatPropertyLiveChild::Impl final:pal4::IPropertyActionTaskRuntime,pal4::ICastPropertyActionRuntime,pal4::IThrowPropertyActionRuntime,pal4::IEventSubscriptionRuntime,ICombatMessageActionServices {
 CombatStuntActionDependencies& d;ObjectMemory& m;const std::uint32_t child,record,source,target;Kind kind;
 CombatPropertyActorEvents events;CombatPropertyLiveServices services;CombatPropertyTerminal terminal;std::unique_ptr<CombatPropertyEffectEvents> effects;CombatPropertyActionChild action;
 std::unique_ptr<CombatAnimationCommandOwner> commands;std::map<std::uint32_t,std::uint32_t> subscriptions;std::vector<std::uint32_t> candidates;std::size_t cursor{};bool iterator{},message_started{},started{};
 static std::uint32_t Address(std::uint32_t id){if(!id || id>0x7ffffu)throw std::invalid_argument("Property actor ID");return 0x80000000u+id*0x1000u;}
 std::uint32_t Id(std::uint32_t a)const{if(a<=0x80000000u || (a-0x80000000u)%0x1000u)throw std::invalid_argument("Property actor address");const auto id=(a-0x80000000u)/0x1000u;if(!d.actors.Contains(id))throw std::invalid_argument("Property actor retired");return id;}
 Impl(CombatStuntActionDependencies& x,ChapterCombatStatsActors& stats,ObjectMemory& memory,std::uint32_t c,std::uint32_t r,CombatPropertyRecord row,std::uint32_t s,std::uint32_t t,Kind k,pal4::IThrowPropertyTaskRuntime* projectile)
 :d(x),m(memory),child(c),record(r),source(s),target(t),kind(k),events(d.actors,d.skills,stats,d.state),services(d,events,r),terminal(row,Address(s),Address(t),services.Callbacks()),action(c,k==Kind::direct?CombatPropertyActionChild::Kind::direct:k==Kind::cast?CombatPropertyActionChild::Kind::cast:CombatPropertyActionChild::Kind::throwing,terminal,this,this,*this,this,projectile){}
 std::uint32_t ReadWord(std::uint32_t a)override{if(a==0x8b8b64u)return d.router.Key("effect_end");if(a==0x8b5940u)return d.router.Key("ae_attach_effect");return m.ReadDword(a);}
 void WriteWord(std::uint32_t a,std::uint32_t v)override{m.WriteDword(a,v);}std::uint8_t ReadByte(std::uint32_t a)override{return m.ReadByte(a);}void WriteByte(std::uint32_t a,std::uint8_t v)override{m.WriteByte(a,v);}
 float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(ReadWord(a));}void WriteFloat(std::uint32_t a,float v)override{WriteWord(a,std::bit_cast<std::uint32_t>(v));}
 void ResetEffect(std::uint32_t a)override{WriteWord(a,0xffffffffu);WriteWord(a+4u,0u);}
 void DestroyEmbeddedProperty(std::uint32_t)override{throw std::logic_error("Property child image belongs to parent");}
 void AccumulateElapsed(float dt)override{const auto a=child+240u+0x20u;WriteFloat(a,ReadFloat(a)+dt);}
 bool ThrowComplete(std::uint32_t a)override{if(a!=child+240u)throw std::invalid_argument("Property projectile identity");const auto duration=ReadFloat(a+0x14u),elapsed=ReadFloat(a+0x20u);return duration>=0 && elapsed>=duration;}
 void DestroyEmbedded(std::uint32_t)override{throw std::logic_error("Property child image belongs to parent");}void DestroyBase(std::uint32_t)override{throw std::logic_error("Property child image belongs to parent");}
 void StartAction(std::uint32_t a)override{if(a!=child)throw std::invalid_argument("Property child identity");(void)d.messages.Start(child,source,Address(source),kind==Kind::direct?"z08":"z09",*this);message_started=true;}
 void StopAction(std::uint32_t a,std::uint32_t context)override{if(a!=child || !message_started)throw std::logic_error("Property message not started");d.messages.Stop(a,context);message_started=false;}
 bool IsActionPending(std::uint32_t a)override{return d.messages.Complete(a);}void ResetEmbedded(std::uint32_t)override{}
 void ProcessAnimationCommand(std::uint32_t a,std::string_view name)override{if(!commands)throw std::logic_error("Property commands unavailable");commands->Process(a,name);}int CleanupCommand(std::string_view)override{return 0;}
 std::uint32_t TargetIterator(std::uint32_t a)override{if(iterator || !d.stage)throw std::logic_error("Property iterator unavailable");auto id=Id(a);const auto& group=d.actors.Kind(id)==CombatActorKind::player?d.stage->PlayerStage():d.stage->Stage();candidates.clear();for(auto x:group)candidates.push_back(Address(x));cursor=0;iterator=true;return 1;}
 bool IteratorAtEnd(std::uint32_t c)override{if(c!=1 || !iterator)throw std::logic_error("Property iterator");return cursor==candidates.size();}std::uint32_t IteratorCurrent(std::uint32_t c)override{if(IteratorAtEnd(c))throw std::out_of_range("Property iterator");return candidates[cursor];}void IteratorNext(std::uint32_t c)override{if(IteratorAtEnd(c))throw std::out_of_range("Property iterator");++cursor;}void DestroyIterator(std::uint32_t c)override{if(c!=1 || !iterator)throw std::logic_error("Property iterator");iterator=false;candidates.clear();}
 bool ActorReady(std::uint32_t a)override{return d.state.ReadyForAction(Id(a));}void ActorSetState(std::uint32_t a,std::uint32_t v)override{d.motion.Update(Id(a),v);}
 pal4::PropertyTaskEffectHandle CreateActorEffect(std::uint32_t a,std::string_view n,std::uint32_t hook)override{if(n!="EFF15" || hook!=pal4::CastPropertyActionTask::kEffectHook)throw std::invalid_argument("Property cast effect");auto id=Id(a);auto h=d.attachments.CreateNamed(id,d.motion.ActorImage(id),n,"hook_area");return {h.id,h.owner};}
 void ResetTemporaryEffect(pal4::PropertyTaskEffectHandle& h)override{pal4::EffectSystemHandleWords v{h.first,h.second};pal4::EffectHandle::ResetThunk(v);h={v.id,v.system};}
 std::uint32_t EventKey(std::string_view n)override{return d.router.Key(n);}std::uint32_t EventRouter()override{return 1;}
 std::uint32_t Register(std::uint32_t r,std::uint32_t mode,std::uint32_t key,std::uint32_t owner,std::uint32_t)override{if(r!=1 || mode!=2 || owner!=child)throw std::invalid_argument("Property subscription");auto token=d.router.Subscribe(key,mode,[](std::uint32_t){});subscriptions.emplace(token,key);return token;}
 bool TryClearOwnedSlots(std::uint32_t a,std::uint32_t first,std::uint32_t count)override{if(a!=child || first!=216u || count!=2u)throw std::invalid_argument("Property subscription range");for(unsigned i=0;i<count;++i){auto slot=a+first+8u*i,token=ReadWord(slot);if(token){if(!subscriptions.contains(token))throw std::logic_error("foreign Property subscription");(void)d.router.Unsubscribe(token);subscriptions.erase(token);}WriteWord(slot,0);WriteWord(slot+4u,0);}return true;}
 std::uint32_t FindEventGroup(std::uint32_t,std::uint32_t)override{throw std::logic_error("Property uses router tokens");}void ReleaseOwnedSlot(std::uint32_t)override{throw std::logic_error("Property uses router tokens");}void FreeNode(std::uint32_t)override{throw std::logic_error("Property uses router tokens");}
 ActorPlayback& Playback(std::uint32_t id)override{return d.actors.Kind(id)==CombatActorKind::player?d.actors.Player(id).Cache().Current().playback:d.actors.Monster(id).Playback();}
 void BeginEffects(std::uint32_t a)override{commands=std::make_unique<CombatAnimationCommandOwner>(m,d.actors,d.effects,d.frame_scale,a,CombatAnimationTaskKind::message);}void ReleaseEffects(std::uint32_t a)override{commands->ReleaseTask(a);commands.reset();}
 bool OwnsEffectEvent(std::uint32_t e)const override{return d.effect_messages.OwnsEffectEvent(e);}
 std::uint8_t PlayAction(std::uint32_t a,std::uint32_t id,std::string_view name)override{if(a!=child || id!=source || d.actors.Kind(id)!=CombatActorKind::player)throw std::invalid_argument("Property action source");d.actors.Player(id).Cache().PlayAction(name,0,[this]{(void)d.skill_system.SkillSystemAddress();});return 1;}
 bool AnimationComplete(std::uint32_t,std::uint32_t id,std::string_view name)override{auto& p=Playback(id);const auto current=p.Action();const bool same=current.size()==name.size() && std::equal(current.begin(),current.end(),name.begin(),[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);});return !same || p.Completed();}bool EffectSlotActive(std::uint32_t slot)override{return commands->SlotActive(slot);}void HandleEffectEvent(std::uint32_t slot,std::uint32_t,bool active)override{if(active)throw std::invalid_argument("Property effect activation");commands->ReleaseSlot(slot);}
 std::uint32_t ProcessCommand(std::uint32_t a,std::string_view n)override{if(a!=child)throw std::invalid_argument("Property command child");action.AnimationCommand(n);return 0;}std::uint32_t ProcessEffectMessage(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{return 0;}
};
CombatPropertyLiveChild::CombatPropertyLiveChild(CombatStuntActionDependencies& d,ChapterCombatStatsActors& stats,ObjectMemory& m,std::uint32_t c,std::uint32_t r,CombatPropertyRecord row,std::uint32_t source,std::uint32_t target,Kind kind,pal4::IThrowPropertyTaskRuntime* projectile):impl_(std::make_unique<Impl>(d,stats,m,c,r,row,source,target,kind,projectile)){}
CombatPropertyLiveChild::~CombatPropertyLiveChild(){if(impl_->started || impl_->message_started || !impl_->subscriptions.empty())std::terminate();}
void CombatPropertyLiveChild::Start(){auto& p=*impl_;if(p.started)throw std::logic_error("Property child already started");p.effects=std::make_unique<CombatPropertyEffectEvents>(p.m,p.d.effects,p.d.effect_messages,p.d.attachments,p.d.router,p.child,static_cast<unsigned>(p.kind),[](auto id){return Impl::Address(id);});try{p.action.Start();p.started=true;}catch(...){if(p.message_started){p.d.messages.Stop(p.child,0);p.message_started=false;}(void)p.TryClearOwnedSlots(p.child,216u,2u);p.effects.reset();throw;}}
void CombatPropertyLiveChild::Update(float dt){if(!impl_->started)throw std::logic_error("Property child not started");if(impl_->commands)impl_->commands->SyncAttachments();impl_->action.Update(dt);}
bool CombatPropertyLiveChild::Complete(){return impl_->action.Complete();}
void CombatPropertyLiveChild::Stop(std::uint32_t context){if(!impl_->started)throw std::logic_error("Property child not started");impl_->action.Stop(context);impl_->started=false;impl_->effects.reset();}
}
