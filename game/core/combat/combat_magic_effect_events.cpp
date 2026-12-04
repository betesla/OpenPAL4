#include "core/combat/combat_magic_effect_events.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/magic_action_task.h"
#include <map>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
struct CombatMagicEffectEvents::Impl {
    struct Binding{std::uint32_t task,token;};using Key=std::pair<std::uint32_t,std::uint32_t>;
    EffectPlayback& playback;CombatEffectMessageOwner& messages;pal4::NativeScriptEventRouter& router;
    pal4::IMagicActionProcessRuntime& process;pal4::ICastMagicTaskRuntime& cast;
    std::uint32_t subscription{};std::map<Key,Binding> bindings;
    static Key KeyOf(EffectPlayback::Handle h){return {h.id,h.system};}
    Impl(EffectPlayback& p,CombatEffectMessageOwner& m,pal4::NativeScriptEventRouter& r,pal4::IMagicActionProcessRuntime& action,pal4::ICastMagicTaskRuntime& c)
        :playback(p),messages(m),router(r),process(action),cast(c){
        subscription=router.Subscribe(router.Key("effect_message"),2u,[this](std::uint32_t event){
            if(!messages.OwnsEffectEvent(event))return;
            const auto h=messages.ReadEffectEvent(event);const auto it=bindings.find(KeyOf({h.object,h.generation}));
            if(it!=bindings.end()){const auto binding=it->second;(void)pal4::MagicActionTask::HandleAnimationEvent(binding.task,binding.token,messages.ReadEffectText(event),process,cast);}
        });
        try{playback.BindFinishListener(this,[this](auto handle,auto){const auto it=bindings.find(KeyOf(handle));
            if(it!=bindings.end()){const auto binding=it->second;bindings.erase(it);pal4::MagicActionTask::HandleCompletionEvent(binding.task,binding.token,process);}});}
        catch(...){(void)router.Unsubscribe(subscription);throw;}
    }
    ~Impl(){playback.UnbindFinishListener(this);(void)router.Unsubscribe(subscription);}
};
CombatMagicEffectEvents::CombatMagicEffectEvents(EffectPlayback& p,CombatEffectMessageOwner& m,pal4::NativeScriptEventRouter& r,pal4::IMagicActionProcessRuntime& action,pal4::ICastMagicTaskRuntime& cast)
    :impl_(std::make_unique<Impl>(p,m,r,action,cast)){}
CombatMagicEffectEvents::~CombatMagicEffectEvents()=default;
void CombatMagicEffectEvents::Register(std::uint32_t task,EffectPlayback::Handle handle,std::uint32_t token){
    if(!task || !token || !impl_->playback.Contains(handle))throw std::invalid_argument("invalid Combat Magic effect binding");
    if(!impl_->bindings.emplace(Impl::KeyOf(handle),Impl::Binding{task,token}).second)throw std::logic_error("Combat Magic effect already bound");
}
void CombatMagicEffectEvents::Unregister(std::uint32_t task)noexcept{for(auto it=impl_->bindings.begin();it!=impl_->bindings.end();)if(it->second.task==task)it=impl_->bindings.erase(it);else ++it;}
}
