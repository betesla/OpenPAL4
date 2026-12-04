#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include "core/effects/effect_playback.h"
#include "core/characters/actor_manager_main_event_handlers.h"
#include "core/objects/game_object_frame_lifecycle.h"
#include <stdexcept>

namespace pal4::portable {
namespace { [[noreturn]] void Unbound(){throw std::logic_error("Combat manager lifecycle operation is not bound");} }
struct CombatActorManagerIdentity::Impl final : IGameObjectFrameLifecycleRuntime {
    ChapterCombatSystemOwner& system;EffectPlayback& effects;std::uint32_t token{};
    Impl(ChapterCombatSystemOwner& s,EffectPlayback& e):system(s),effects(e){
        if(system.ReadWord(system.Token()+424u) || !effects.GroupToken())
            throw std::logic_error("Combat manager identity requires an unpublished System and live effect group");
        token=system.Memory().Allocate(400u);
        if(!token)throw std::bad_alloc();
        try {
            if(token==effects.GroupToken())throw std::logic_error("Combat manager and effect-group tokens collide");
            (void)GameObjectFrameLifecycle::ConstructHostManaged(token,*this);
            for(std::uint32_t offset=304u;offset<384u;offset+=4u)system.Memory().WriteDword(token+offset,0u);
            system.Memory().WriteDword(token+384u,0xffffffffu);system.Memory().WriteDword(token+388u,0u);
            system.Memory().WriteDword(token+392u,0xffffffffu);system.Memory().WriteDword(token+396u,0u);
            system.Memory().WriteDword(token,ActorManagerLifecycle::kVtable);
            system.WriteWord(system.Token()+424u,token);
        } catch(...) {(void)system.Memory().Free(token);token=0u;throw;}
    }
    std::uint32_t ReadWord(std::uint32_t a) override{return system.Memory().ReadDword(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v) override{system.Memory().WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v) override{system.Memory().WriteByte(a,v);}
    void InitEffectSystem(std::uint32_t object) override{
        if(object!=token || !effects.GroupToken())throw std::logic_error("Combat manager lost its actual effect group");
    }
    std::uint32_t Allocate(std::uint32_t) override{Unbound();}
    void Free(std::uint32_t) override{Unbound();}
    void ResetManager(std::uint32_t) override{Unbound();}
    void CleanupTree(std::uint32_t,std::uint32_t) override{Unbound();}
    void GetFirstElement(std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t NextNode(std::uint32_t) override{Unbound();}
    void RemoveNode(std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t DestroyEffectSystem(std::uint32_t) override{Unbound();}
    void DisableEffectSystem(std::uint32_t) override{Unbound();}
    std::uint32_t GameInstance() override{Unbound();}
    std::uint32_t CombatSystem() override{return system.Token();}
    std::uint32_t CurrentCameraSlot(std::uint32_t) override{Unbound();}
    void EnableEffectSystem(std::uint32_t,std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t InitializeManagers(std::uint32_t) override{Unbound();}
};
CombatActorManagerIdentity::CombatActorManagerIdentity(ChapterCombatSystemOwner& s,EffectPlayback& e)
    :impl_(std::make_unique<Impl>(s,e)){}
CombatActorManagerIdentity::~CombatActorManagerIdentity(){try{Close();}catch(...){std::terminate();}}
std::uint32_t CombatActorManagerIdentity::Token() const noexcept{return impl_->token;}
EffectPlayback& CombatActorManagerIdentity::Effects() const{
    if(!impl_->token)throw std::logic_error("Combat manager identity is retired");
    return impl_->effects;
}
void CombatActorManagerIdentity::BindEvent(std::uint32_t index,std::uint32_t subscription,std::uint32_t key){
    auto& p=*impl_;
    if(!p.token || index>=10u || !subscription || !key || p.system.ReadWord(p.system.Token()+424u)!=p.token)
        throw std::invalid_argument("invalid Combat manager event binding");
    const auto slot=p.token+304u+index*8u;
    if(p.system.Memory().ReadDword(slot) || p.system.Memory().ReadDword(slot+4u))
        throw std::logic_error("Combat manager event slot already bound");
    p.system.Memory().WriteDword(slot,subscription);p.system.Memory().WriteDword(slot+4u,key);
}
void CombatActorManagerIdentity::UnbindEvent(std::uint32_t index,std::uint32_t subscription,std::uint32_t key){
    auto& p=*impl_;
    if(!p.token || index>=10u || !subscription || !key)throw std::invalid_argument("invalid Combat manager event unbind");
    const auto slot=p.token+304u+index*8u;
    if(p.system.Memory().ReadDword(slot)!=subscription || p.system.Memory().ReadDword(slot+4u)!=key)
        throw std::logic_error("Combat manager event slot changed");
    p.system.Memory().WriteDword(slot,0u);p.system.Memory().WriteDword(slot+4u,0u);
}
void CombatActorManagerIdentity::Close(){
    auto& p=*impl_;if(!p.token)return;
    if(p.system.ReadWord(p.system.Token()+424u)!=p.token)throw std::logic_error("Combat manager publication changed");
    if(p.effects.ActiveCount() || p.effects.PendingCount() || p.effects.CachedCount())
        throw std::logic_error("Combat manager effect group is not drained");
    for(std::uint32_t offset=304u;offset<384u;offset+=4u)
        if(p.system.Memory().ReadDword(p.token+offset))throw std::logic_error("Combat manager subscriptions remain live");
    p.system.WriteWord(p.system.Token()+424u,0u);
    (void)p.system.Memory().Free(p.token);p.token=0u;
}
}
