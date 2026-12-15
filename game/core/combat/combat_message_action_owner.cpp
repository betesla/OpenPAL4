#include "core/combat/combat_message_action_owner.h"
#include "core/characters/actor_playback.h"
#include "core/combat/combat_actor_registry.h"
#include "core/objects/object_memory.h"
#include "core/combat/combat_process_message_task.h"
#include "core/scripting/native_script_event_router.h"
#include <cstddef>
#include <map>
#include <span>
#include <stdexcept>
#include <string>

namespace pal4::portable {
struct CombatMessageActionOwner::Impl final : ICombatProcessMessageFlowRuntime,
    ICombatProcessMessageDispatchRuntime {
    struct Binding {
        std::uint32_t actor{}, address{}, animation{}, effect{};
        std::string action;
        ICombatMessageActionServices* services{};
        ActorPlayback* playback{};
        CombatActorRegistry::Lease lease;
        bool effects{}, amf_active{}; unsigned callbacks{};
    };
    ObjectMemory& memory; CombatActorRegistry& registry; NativeScriptEventRouter& router;
    std::map<std::uint32_t,Binding> bindings;
    std::uint32_t active{};
    Impl(ObjectMemory& m,CombatActorRegistry& r,NativeScriptEventRouter& e):memory(m),registry(r),router(e){
        static const int domain{}; router.ClaimTypedPayloadOwner(this,&domain);
    }
    ~Impl(){if(!bindings.empty())std::terminate();router.ReleaseTypedPayloadOwner(this);}
    Binding& At(std::uint32_t task){const auto i=bindings.find(task);if(i==bindings.end())throw std::out_of_range("foreign Combat message task");return i->second;}
    struct Scope {Impl& p;std::uint32_t previous;Scope(Impl& p,std::uint32_t task):p(p),previous(p.active){p.active=task;}~Scope(){p.active=previous;}};
    struct Callback {Binding& binding;explicit Callback(Binding& b):binding(b){++binding.callbacks;}~Callback(){--binding.callbacks;}};
    void RegisterSubscriptions(std::uint32_t task) override {
        auto& b=At(task);Callback callback(b);b.services->BeginEffects(task);b.effects=true;
        const auto animation_key=router.Key("ae_animation_message"),effect_key=router.Key("effect_message");
        b.animation=router.Subscribe(animation_key,2,[this,task](std::uint32_t event){
            if(router.CurrentTypedPayloadOwner()!=this)return;
            auto& b=At(task);Callback callback(b);Scope scope(*this,task);(void)CombatProcessMessageTask::HandleAnimationMessage(task,event,*this);
        });
        memory.WriteDword(task+80u,b.animation);memory.WriteDword(task+84u,animation_key);
        b.effect=router.Subscribe(effect_key,2,[this,task](std::uint32_t event){
            auto& b=At(task);Callback callback(b);if(!b.services->OwnsEffectEvent(event))return;
            Scope scope(*this,task);(void)CombatProcessMessageTask::HandleEffectMessage(task,event,*this);
        });
        memory.WriteDword(task+88u,b.effect);memory.WriteDword(task+92u,effect_key);
        auto* playback=b.services->AnimationPlayback(b.actor);
        if(!playback)return;
        playback->SubscribeMessageCallback(&b,[this,task](std::span<const std::byte> message){
            auto& current=At(task);if(current.amf_active)throw std::logic_error("Combat AMF dispatch reentered");
            if(message.size()<192u || message.size()>0xffffffffu)throw std::invalid_argument("Combat AMF message size");
            Callback callback(current);
            current.amf_active=true;
            struct ResetAmf {Binding& binding;~ResetAmf(){binding.amf_active=false;}} reset{current};
            const auto data=memory.Allocate(static_cast<std::uint32_t>(message.size()));
            struct Retire{ObjectMemory& m;std::uint32_t data,record{};~Retire(){if(record)(void)m.Free(record);if(data)(void)m.Free(data);}} retire{memory,data,0};
            for(std::size_t i=0;i<message.size();++i)memory.WriteByte(data+static_cast<std::uint32_t>(i),std::to_integer<std::uint8_t>(message[i]));
            retire.record=memory.Allocate(8u);memory.WriteDword(retire.record,current.address);memory.WriteDword(retire.record+4u,data);
            Scope scope(*this,task);
            (void)CombatProcessMessageTask::HandleAnimationMessage(task,retire.record,*this);
        });
        b.playback=playback;
    }
    std::uint8_t ProcessAction(std::uint32_t task) override {auto& b=At(task);Callback callback(b);return b.services->PlayAction(task,b.actor,b.action);}
    void ClearSubscriptions(std::uint32_t task) override {
        auto& b=At(task);if(b.callbacks)throw std::logic_error("cannot release an active Combat message callback");
        if(b.playback){b.playback->UnsubscribeMessageCallback(&b);b.playback=nullptr;}
        if(b.animation){(void)router.Unsubscribe(b.animation);b.animation=0;}
        if(b.effect){(void)router.Unsubscribe(b.effect);b.effect=0;}
        for(unsigned offset=80;offset<96;offset+=4)memory.WriteDword(task+offset,0);
    }
    void HandleEffectEvent(std::uint32_t slot,std::uint32_t context,bool enabled) override {auto& b=At(active);Callback callback(b);b.services->HandleEffectEvent(slot,context,enabled);}
    bool IsAnimationComplete(std::uint32_t task) override {auto& b=At(task);return b.services->AnimationComplete(task,b.actor,b.action);}
    bool EffectSlotActive(std::uint32_t slot) override {return At(active).services->EffectSlotActive(slot);}
    void CallActorCommand(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("Combat actor command is not a message action operation");}
    std::uint32_t ReadWord(std::uint32_t a) override{return memory.ReadDword(a);}
    std::uint32_t GetDialogData(std::uint32_t e) override{return memory.ReadDword(e);}
    std::uint32_t DispatchAnimationMessage(std::uint32_t task,std::uint32_t payload) override {
        std::string name;for(std::uint32_t i=0;i<64u;++i){const auto c=memory.ReadByte(payload+128u+i);if(!c)return At(task).services->ProcessCommand(task,name);name.push_back(static_cast<char>(c));}
        throw std::invalid_argument("unterminated Combat AMF name");
    }
    std::uint32_t DispatchEffectMessage(std::uint32_t task,std::uint32_t first,std::uint32_t second,std::uint32_t payload) override {
        return At(task).services->ProcessEffectMessage(task,first,second,payload);
    }
    void Release(std::uint32_t task){auto& b=At(task);ClearSubscriptions(task);if(b.effects){{Callback callback(b);b.services->ReleaseEffects(task);}b.effects=false;}bindings.erase(task);}
};
CombatMessageActionOwner::CombatMessageActionOwner(ObjectMemory& m,CombatActorRegistry& r,NativeScriptEventRouter& e):impl_(std::make_unique<Impl>(m,r,e)){}
CombatMessageActionOwner::~CombatMessageActionOwner()=default;
std::uint8_t CombatMessageActionOwner::Start(std::uint32_t task,std::uint32_t actor,std::uint32_t address,std::string_view action,ICombatMessageActionServices& services){
    auto& p=*impl_;if(!task || !actor || actor>0x7ffffu || address!=0x80000000u+actor*0x1000u || action.empty() || p.memory.ReadDword(task+60u)!=address)throw std::invalid_argument("Combat message task identity");
    Impl::Binding binding;binding.actor=actor;binding.address=address;binding.action=action;binding.services=&services;binding.lease=p.registry.Retain(actor);
    if(!p.bindings.emplace(task,std::move(binding)).second)throw std::logic_error("Combat message task already bound");
    try{Impl::Scope scope(p,task);return CombatProcessMessageTask::StartAction(task,p);}
    catch(...){p.Release(task);throw;}
}
bool CombatMessageActionOwner::Complete(std::uint32_t task){auto& p=*impl_;auto& b=p.At(task);Impl::Callback callback(b);Impl::Scope scope(p,task);return CombatProcessMessageTask::IsActionComplete(task,p);}
void CombatMessageActionOwner::Stop(std::uint32_t task,std::uint32_t context){auto& p=*impl_;{Impl::Scope scope(p,task);(void)CombatProcessMessageTask::StopAction(task,context,p);}p.Release(task);}
void CombatMessageActionOwner::Release(std::uint32_t task){impl_->Release(task);}
}
