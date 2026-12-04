#include "core/combat/combat_property_effect_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include "core/characters/property_action_task.h"
#include "core/combat/cast_property_action_task.h"
#include "core/combat/throw_property_action_task.h"
#include "core/effects/effect_handle.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
struct CombatPropertyEffectEvents::Impl final:pal4::IPropertyActionEventRuntime {
 ObjectMemory& memory;EffectPlayback& playback;CombatEffectMessageOwner& messages;CombatActorEffectOwner& attachments;pal4::NativeScriptEventRouter& router;
 const std::uint32_t child;const unsigned kind;std::function<std::uint32_t(std::uint32_t)> actor_address;std::uint32_t attach_sub{},message_sub{};
 Impl(ObjectMemory& m,EffectPlayback& p,CombatEffectMessageOwner& e,CombatActorEffectOwner& a,pal4::NativeScriptEventRouter& r,std::uint32_t c,unsigned k,std::function<std::uint32_t(std::uint32_t)> address):memory(m),playback(p),messages(e),attachments(a),router(r),child(c),kind(k),actor_address(std::move(address)){
  if(!child || !actor_address)throw std::invalid_argument("Property effect event services");
  attach_sub=router.Subscribe(router.Key("ae_attach_effect"),2u,[this](std::uint32_t event){if(!attachments.OwnsAttachPayload(event))return;if(kind==1)(void)pal4::CastPropertyActionTask::HandleEffectEvent(child,event,*this);else if(kind==2)(void)pal4::ThrowPropertyActionTask::HandleEffectEvent(child,event,*this);else (void)pal4::PropertyActionTask::HandleEffectEvent(child,event,*this);});
  try{message_sub=router.Subscribe(router.Key("effect_message"),2u,[this](std::uint32_t event){if(!messages.OwnsEffectEvent(event))return;auto effect=messages.ReadEffectEvent(event);auto name=messages.ReadEffectText(event);if(kind==1)(void)pal4::CastPropertyActionTask::HandleAnimationEvent(child,{effect.object,effect.generation},name,*this);else if(kind==2)(void)pal4::ThrowPropertyActionTask::HandleAnimationEvent(child,{effect.object,effect.generation},name,*this);else (void)pal4::PropertyActionTask::HandleAnimationEvent(child,{effect.object,effect.generation},name,*this);});
   playback.BindFinishListener(this,[this](auto h,auto){const auto event=memory.Allocate(8u);try{memory.WriteDword(event,h.id);memory.WriteDword(event+4u,h.system);if(kind==1)(void)pal4::CastPropertyActionTask::HandleCompletionEvent(child,event,*this);else if(kind==2)(void)pal4::ThrowPropertyActionTask::HandleCompletionEvent(child,event,*this);else (void)pal4::PropertyActionTask::HandleCompletionEvent(child,event,*this);}catch(...){(void)memory.Free(event);throw;}(void)memory.Free(event);});
  }catch(...){if(message_sub)(void)router.Unsubscribe(message_sub);(void)router.Unsubscribe(attach_sub);throw;}
 }
 ~Impl(){playback.UnbindFinishListener(this);(void)router.Unsubscribe(message_sub);(void)router.Unsubscribe(attach_sub);}
 std::uint32_t ReadWord(std::uint32_t p)override{return memory.ReadDword(p);}void WriteWord(std::uint32_t p,std::uint32_t v)override{memory.WriteDword(p,v);}void WriteByte(std::uint32_t p,std::uint8_t v)override{memory.WriteByte(p,v);}
 pal4::PropertyTaskEffectHandle CopyEffectPair(std::uint32_t p)override{return {ReadWord(p),ReadWord(p+4u)};}
 std::string_view EffectName(const pal4::PropertyTaskEffectHandle& h)override{return playback.Name({h.first,h.second});}
 int ResetEffectPair(pal4::PropertyTaskEffectHandle& h)override{pal4::EffectSystemHandleWords value{h.first,h.second};pal4::EffectHandle::ResetThunk(value);h={value.id,value.system};return 0;}
 std::uint32_t EffectOwner(std::uint32_t event)override{return actor_address(attachments.AttachPayload(event).actor);}
 std::uint32_t PrepareEffectCompletion(const pal4::PropertyTaskEffectHandle&)override{return 0u;}
};
CombatPropertyEffectEvents::CombatPropertyEffectEvents(ObjectMemory& m,EffectPlayback& p,CombatEffectMessageOwner& e,CombatActorEffectOwner& a,pal4::NativeScriptEventRouter& r,std::uint32_t c,unsigned k,std::function<std::uint32_t(std::uint32_t)> actor):impl_(std::make_unique<Impl>(m,p,e,a,r,c,k,std::move(actor))){}
CombatPropertyEffectEvents::~CombatPropertyEffectEvents()=default;
pal4::IPropertyActionEventRuntime& CombatPropertyEffectEvents::Runtime()noexcept{return *impl_;}
}
