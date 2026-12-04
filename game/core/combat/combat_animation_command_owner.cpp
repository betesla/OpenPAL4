#include "core/combat/combat_animation_command_owner.h"

#include "core/combat/combat_effect_config_keys.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_model_binding.h"
#include "combat_hook_transform.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
EffectPlayback::Handle Handle(CombatEffectHandle h){return {h.object,h.generation};}
CombatEffectHandle Handle(EffectPlayback::Handle h){return {h.id,h.system};}
}

struct CombatEffectMessageOwner::Impl final {
    ObjectMemory& memory;EffectPlayback& effects;NativeScriptEventRouter& router;
    std::vector<std::uint32_t> events;
    Impl(ObjectMemory& m,EffectPlayback& e,NativeScriptEventRouter& r):memory(m),effects(e),router(r){
        router.ClaimTypedPayloadOwner(this,&effects);
        try{effects.BindMessageListener(this,[this](auto handle,auto text){Emit(handle,text);});}
        catch(...){router.ReleaseTypedPayloadOwner(this);throw;}
    }
    ~Impl(){if(!events.empty())std::terminate();effects.UnbindMessageListener(this);try{router.ReleaseTypedPayloadOwner(this);}catch(...){std::terminate();}}
    void Emit(EffectPlayback::Handle handle,std::string_view text){
        if(text.size()>std::numeric_limits<std::uint32_t>::max()-2u)throw std::length_error("Combat effect message is too long");
        const auto payload=memory.Allocate(24);std::uint32_t text_buffer{};
        struct Cleanup{ObjectMemory& memory;std::vector<std::uint32_t>& events;std::uint32_t payload;std::uint32_t& text;
            ~Cleanup(){if(!events.empty()&&events.back()==payload)events.pop_back();if(text)(void)memory.Free(text);(void)memory.Free(payload);}} cleanup{memory,events,payload,text_buffer};
        if(!text.empty()){
            text_buffer=memory.Allocate(static_cast<std::uint32_t>(text.size()+2));
            memory.WriteByte(text_buffer,0);
            for(std::size_t i=0;i<text.size();++i)memory.WriteByte(text_buffer+1+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(text[i]));
            memory.WriteByte(text_buffer+1+static_cast<std::uint32_t>(text.size()),0);
        }
        memory.WriteDword(payload,handle.id);memory.WriteDword(payload+4,handle.system);memory.WriteDword(payload+8,1);
        memory.WriteDword(payload+12,text_buffer?text_buffer+1:0);memory.WriteDword(payload+16,static_cast<std::uint32_t>(text.size()));memory.WriteDword(payload+20,static_cast<std::uint32_t>(text.size()));
        events.push_back(payload);(void)router.DispatchTyped("effect_message",payload,this);
    }
    bool Owns(std::uint32_t token)const noexcept{return router.CurrentTypedPayloadOwner()==this && !events.empty() && events.back()==token;}
};
CombatEffectMessageOwner::CombatEffectMessageOwner(ObjectMemory& m,EffectPlayback& e,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(m,e,r)){}
CombatEffectMessageOwner::~CombatEffectMessageOwner()=default;
bool CombatEffectMessageOwner::OwnsEffectEvent(std::uint32_t value)const noexcept{return impl_->Owns(value);}
CombatEffectHandle CombatEffectMessageOwner::ReadEffectEvent(std::uint32_t value)const{Require(impl_->Owns(value),"foreign or expired Combat effect event");return {impl_->memory.ReadDword(value),impl_->memory.ReadDword(value+4)};}
std::string CombatEffectMessageOwner::ReadEffectText(std::uint32_t value)const{Require(impl_->Owns(value),"foreign or expired Combat effect event");const auto address=impl_->memory.ReadDword(value+12u),length=impl_->memory.ReadDword(value+16u);std::string text;text.reserve(length);for(std::uint32_t i=0;i<length;++i)text.push_back(static_cast<char>(impl_->memory.ReadByte(address+i)));return text;}

struct CombatAnimationCommandOwner::Impl final : ICombatAnimationCommandRuntime {
    struct Attachment{EffectPlayback::Handle handle;std::uint32_t frame;const pal4::portable::Actor* actor;const ActorPlayback* playback;};
    ObjectMemory& memory;CombatActorRegistry& actors;EffectPlayback& effects;float& scale;
    const std::uint32_t task,actor_token,actor_id;const CombatAnimationTaskKind kind;CombatActorRegistry::Lease lease;
    std::map<std::uint32_t,std::uint32_t> texts;
    std::vector<EffectPlayback::Handle> callbacks;
    std::vector<Attachment> attachments;
    std::optional<AnimationStringTableData> entry;
    EffectPlayback::Handle frame_handle{0xffffffffu,0};
    bool busy{},released{};
    static std::uint32_t Decode(std::uint32_t token){
        if(token<0x80001000u || (token&0xfffu))throw std::invalid_argument("invalid Combat actor token");
        return (token-0x80000000u)/0x1000u;
    }
    Impl(ObjectMemory& m,CombatActorRegistry& a,EffectPlayback& e,float& s,std::uint32_t t,CombatAnimationTaskKind k)
        :memory(m),actors(a),effects(e),scale(s),task(t),actor_token(m.ReadDword(t+60)),actor_id(Decode(actor_token)),kind(k),lease(a.Retain(actor_id)){
        if((kind!=CombatAnimationTaskKind::physical && kind!=CombatAnimationTaskKind::message) || !task ||
           (kind==CombatAnimationTaskKind::physical && memory.ReadDword(task+276)!=actor_token))throw std::invalid_argument("physical command task actor mismatch");
        for(unsigned i=0;i<5;++i){const auto slot=task+96+24*i;const auto id=memory.ReadDword(slot),group=memory.ReadDword(slot+4);if(id!=0xffffffffu || group || memory.ReadDword(slot+12))throw std::logic_error("physical command slots are not freshly constructed");}
    }
    ~Impl() override{if(!released){try{Release(task);}catch(...){std::terminate();}}}
    void CheckTask(std::uint32_t value)const{Require(!released && value==task && memory.ReadDword(task+60)==actor_token && (kind!=CombatAnimationTaskKind::physical || memory.ReadDword(task+276)==actor_token),"foreign or retired physical command task");}
    void CheckSlot(std::uint32_t slot)const{CheckTask(task);if(slot<task+96 || slot>=task+216 || (slot-task-96)%24)throw std::invalid_argument("foreign physical effect slot");}
    CombatEffectHandle ReadSlot(std::uint32_t slot){CheckSlot(slot);return {memory.ReadDword(slot),memory.ReadDword(slot+4)};}
    ICombatSceneModel& Model(){CheckTask(task);if(actors.Kind(actor_id)==CombatActorKind::player)return actors.Player(actor_id).Cache().CurrentSceneModel();return actors.Monster(actor_id).ModelBinding().SceneModel();}
    void ClearText(std::uint32_t slot){
        auto found=texts.find(slot);const auto stored=memory.ReadDword(slot+12);
        if(found==texts.end()){Require(stored==0,"foreign physical slot text");return;}
        Require(stored==found->second+1,"physical slot text was replaced");
        (void)memory.Free(found->second);texts.erase(found);
        memory.WriteDword(slot+12,0);memory.WriteDword(slot+16,0);memory.WriteDword(slot+20,0);
    }
    void Release(std::uint32_t value){
        CheckTask(value);Require(!busy,"physical command task is executing");
        for(const auto h:callbacks)if(effects.Contains(h) && effects.AttachedCast(h)==task)effects.SetAttachedCast(h,0);
        callbacks.clear();attachments.clear();
        for(unsigned i=0;i<5;++i){const auto slot=task+96+24*i;auto h=Handle(ReadSlot(slot));if(h.system)effects.Release(h,false);memory.WriteDword(slot,h.id);memory.WriteDword(slot+4,h.system);ClearText(slot);}
        released=true;lease.Reset();
    }
    std::uint32_t Actor(std::uint32_t value)override{CheckTask(value);return actor_token;}
    std::uint32_t FindAnimationEntry(std::uint32_t actor,std::string_view name)override{Require(actor==actor_token,"foreign command actor");entry=Model().View().playback.MessageParameters(name);return entry?1u:0u;}
    std::uint32_t ChildClump(std::uint32_t actor)override{Require(actor==actor_token,"foreign command actor");(void)Model().View();return actor_token;}
    const AnimationStringTableData& Entry(std::uint32_t id)const{Require(id==1 && entry.has_value(),"foreign AMD parameter entry");return *entry;}
    std::string Attribute(std::uint32_t id,std::string_view key)override{const auto* value=AnimationStringTable::FindString(Entry(id),key);return value?*value:std::string{};}
    float FloatAttribute(std::uint32_t id,std::string_view key,float fallback)override{const auto* value=AnimationStringTable::FindString(Entry(id),key);return value?static_cast<float>(std::atof(value->c_str())):fallback;}
    int IntAttribute(std::uint32_t id,std::string_view key,int fallback)override{const auto* value=AnimationStringTable::FindString(Entry(id),key);return value?std::atoi(value->c_str()):fallback;}
    bool EffectActive(CombatEffectHandle h)override{return effects.Contains(Handle(h));}
    bool SlotActive(std::uint32_t slot)override{return effects.Contains(Handle(ReadSlot(slot)));}
    void ReleaseSlot(std::uint32_t slot)override{auto h=Handle(ReadSlot(slot));effects.Stop(h);memory.WriteDword(slot,h.id);memory.WriteDword(slot+4,h.system);}
    CombatEffectHandle CreateEffect(std::string_view resource)override{const auto n=std::numeric_limits<float>::max();return Handle(effects.CreateUnpausedAt(resource,{n,n,n},1,false));}
    void StoreSlot(std::uint32_t slot,CombatEffectHandle handle,std::string_view bind)override{
        CheckSlot(slot);if(!effects.Contains(Handle(handle)))throw std::invalid_argument("inactive physical effect");
        ClearText(slot);std::uint32_t storage{};
        if(!bind.empty()){
            if(bind.size()>std::numeric_limits<std::uint32_t>::max()-2u)throw std::length_error("physical effect binding too long");
            storage=memory.Allocate(static_cast<std::uint32_t>(bind.size()+2));
            try{memory.WriteByte(storage,0);for(std::size_t i=0;i<bind.size();++i)memory.WriteByte(storage+1+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(bind[i]));memory.WriteByte(storage+1+static_cast<std::uint32_t>(bind.size()),0);texts.emplace(slot,storage);}
            catch(...){(void)memory.Free(storage);throw;}
        }
        memory.WriteDword(slot+12,storage?storage+1:0);memory.WriteDword(slot+16,static_cast<std::uint32_t>(bind.size()));memory.WriteDword(slot+20,static_cast<std::uint32_t>(bind.size()));
        memory.WriteDword(slot,handle.object);memory.WriteDword(slot+4,handle.generation);
    }
    void SetCallback(CombatEffectHandle handle,std::string_view key,std::uint32_t value)override{
        CheckTask(value);if(key!=CombatEffectConfigKeys::AttachedCast)throw std::invalid_argument("unsupported physical effect callback");
        const auto h=Handle(handle);callbacks.push_back(h);
        try{effects.SetAttachedCast(h,task);}catch(...){callbacks.pop_back();throw;}
    }
    std::uint32_t TaskTarget(std::uint32_t value)override{CheckTask(value);return 0;}
    void SetTarget(CombatEffectHandle,std::string_view,std::uint32_t)override{throw std::logic_error("physical child has no target facet");}
    void AttachActorTransform(CombatEffectHandle handle,std::uint32_t actor)override{
        Require(actor==actor_token,"foreign effect actor");auto& model=Model();const auto view=model.View();effects.SetTransform(Handle(handle),view.position,model.RotationDegrees(),{1,1,1});
    }
    void ApplyBindingRotation(CombatEffectHandle handle)override{effects.SetRotation(Handle(handle),{90,0,0},true);}
    std::uint32_t EffectFrame(CombatEffectHandle handle)override{frame_handle=Handle(handle);Require(effects.Contains(frame_handle),"inactive effect frame");return 1;}
    void ProcessBinding(std::uint32_t clump,std::string_view bind,std::uint32_t frame)override{
        Require(clump==actor_token && frame==1 && effects.Contains(frame_handle),"foreign effect binding");
        if(bind.empty())throw std::invalid_argument("effect hook name is empty");
        auto view=Model().View();const auto hook=FindActorHookFrame(view.actor,bind);
        if(hook){
            // The create position is an offscreen sentinel. Once the actual
            // hook is found, the child frame's translation is hook-local;
            // retain the binding rotation and scale established above.
            effects.SetPosition(frame_handle,{0.f,0.f,0.f});
            attachments.push_back({frame_handle,*hook,&view.actor,&view.playback});Sync();
        }
    }
    void Sync(){
        for(auto it=attachments.begin();it!=attachments.end();){
            if(!effects.Contains(it->handle)){it=attachments.erase(it);continue;}
            auto view=Model().View();Require(&view.actor==it->actor && &view.playback==it->playback,"effect attachment model was replaced");
            std::vector<Matrix> pose;view.playback.SampleFrames(pose);if(it->frame>=pose.size())throw std::out_of_range("effect hook frame outside pose");
            effects.Attach(it->handle,CombatHookWorldTransform(view.actor,pose,view.instance_transform,it->frame));++it;
        }
    }
    void UpdateEffect(CombatEffectHandle handle)override{(void)effects.BeginWaiting(Handle(handle));}
    void ResetTemporaryEffect(CombatEffectHandle)override{}
    void SetTimeScale(float value)override{scale=value;}
    void SetHandsActive(std::uint32_t actor,bool active)override{Require(actor==actor_token,"foreign hand owner");auto* resources=Model().Resources();Require(resources,"physical hand resource owner is unavailable");resources->SetHandActive(false,active);resources->SetHandActive(true,active);}
    std::uint32_t CleanupCommand(std::string_view)override{return 0;}
};
CombatAnimationCommandOwner::CombatAnimationCommandOwner(ObjectMemory& m,CombatActorRegistry& a,EffectPlayback& e,float& s,std::uint32_t task,CombatAnimationTaskKind kind):impl_(std::make_unique<Impl>(m,a,e,s,task,kind)){}
CombatAnimationCommandOwner::~CombatAnimationCommandOwner()=default;
void CombatAnimationCommandOwner::Process(std::uint32_t task,std::string_view command){
    impl_->CheckTask(task);Require(!impl_->busy,"physical command reentered");
    struct Guard{Impl& owner;~Guard(){owner.entry.reset();owner.busy=false;}} guard{*impl_};impl_->busy=true;
    (void)CombatAnimationCommandProcessor::Process(task,command,*impl_);
}
bool CombatAnimationCommandOwner::SlotActive(std::uint32_t slot){return impl_->SlotActive(slot);}
void CombatAnimationCommandOwner::ReleaseSlot(std::uint32_t slot){
    auto h=Handle(impl_->ReadSlot(slot));impl_->effects.Release(h,false);
    impl_->memory.WriteDword(slot,h.id);impl_->memory.WriteDword(slot+4,h.system);
}
void CombatAnimationCommandOwner::SyncAttachments(){impl_->CheckTask(impl_->task);Require(!impl_->busy,"physical command is executing");impl_->Sync();}
void CombatAnimationCommandOwner::ReleaseTask(std::uint32_t task){impl_->Release(task);}
} // namespace pal4::portable
