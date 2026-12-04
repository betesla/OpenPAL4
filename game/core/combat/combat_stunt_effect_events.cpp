#include "core/combat/combat_stunt_effect_events.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/stunt_action_task.h"
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatStuntEffectEvents::Impl {
    struct Binding {std::uint32_t task,token;};
    using Key=std::pair<std::uint32_t,std::uint32_t>;
    EffectPlayback& playback;
    CombatEffectMessageOwner& messages;pal4::NativeScriptEventRouter& router;std::uint32_t subscription{};
    pal4::IStuntActionProcessRuntime& process;
    pal4::IStuntTaskRuntime& stunt;
    std::map<Key,Binding> bindings;
    static Key KeyOf(EffectPlayback::Handle h){return {h.id,h.system};}
    Impl(EffectPlayback& p,CombatEffectMessageOwner& m,pal4::NativeScriptEventRouter& route,pal4::IStuntActionProcessRuntime& r,pal4::IStuntTaskRuntime& s)
        :playback(p),messages(m),router(route),process(r),stunt(s){
        subscription=router.Subscribe(router.Key("effect_message"),2u,[this](std::uint32_t event){
            if(!messages.OwnsEffectEvent(event))return;
            const auto handle=messages.ReadEffectEvent(event);const EffectPlayback::Handle h{handle.object,handle.generation};
            const auto message=messages.ReadEffectText(event);
            const auto it=bindings.find(KeyOf(h));
            if(it!=bindings.end()){
                const auto binding=it->second;
                (void)pal4::StuntActionTask::HandleAnimationEvent(binding.task,binding.token,message,process,stunt);
            }
        });
        try{playback.BindFinishListener(this,[this](auto h,auto){
            const auto it=bindings.find(KeyOf(h));
            if(it!=bindings.end()){
                const auto binding=it->second;
                bindings.erase(it);
                pal4::StuntActionTask::HandleCompletionEvent(binding.task,binding.token,process);
            }
        });}catch(...){(void)router.Unsubscribe(subscription);throw;}
    }
    ~Impl(){playback.UnbindFinishListener(this);(void)router.Unsubscribe(subscription);}
};
CombatStuntEffectEvents::CombatStuntEffectEvents(EffectPlayback& p,CombatEffectMessageOwner& m,pal4::NativeScriptEventRouter& route,pal4::IStuntActionProcessRuntime& r,pal4::IStuntTaskRuntime& s)
    :impl_(std::make_unique<Impl>(p,m,route,r,s)){}
CombatStuntEffectEvents::~CombatStuntEffectEvents()=default;
void CombatStuntEffectEvents::Register(std::uint32_t task,EffectPlayback::Handle effect,std::uint32_t token){
    if(!task || !token || !impl_->playback.Contains(effect))throw std::invalid_argument("invalid Combat stunt effect binding");
    if(!impl_->bindings.emplace(Impl::KeyOf(effect),Impl::Binding{task,token}).second)
        throw std::logic_error("Combat stunt effect already bound");
}
void CombatStuntEffectEvents::Unregister(std::uint32_t task) noexcept{
    for(auto it=impl_->bindings.begin();it!=impl_->bindings.end();)
        if(it->second.task==task)it=impl_->bindings.erase(it);else ++it;
}
}
