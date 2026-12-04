#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/effects/effect_playback.h"
#include "core/characters/actor_manager_combat_visuals.h"
#include "core/effects/effect_handle.h"
#include "core/scripting/native_script_event_router.h"
#include <array>
#include <stdexcept>

namespace pal4::portable {
namespace {constexpr std::uint32_t kActor=0x1000u,kPayload=0x2000u,kPosition=0x3000u;
[[noreturn]] void Unbound(){throw std::logic_error("unsupported Combat manager control event");}}
struct CombatManagerControlEvents::Impl final : IActorManagerCombatVisualRuntime {
    ChapterCombatSystemOwner& system;CombatActorManagerIdentity& manager;CombatActorRegistry& actors;
    CombatJointEventOwner& joint;NativeScriptEventRouter& router;EffectPlayback& effects;
    std::array<std::uint32_t,2> subscriptions{};std::uint32_t actor{};bool busy{},closed{};
    Impl(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,CombatActorRegistry& a,CombatJointEventOwner& j,NativeScriptEventRouter& r)
        :system(s),manager(m),actors(a),joint(j),router(r),effects(m.Effects()){
        if(!m.Token() || s.ReadWord(s.Token()+424u)!=m.Token())throw std::invalid_argument("foreign Combat control manager");
        try{
            subscriptions[0]=router.Subscribe(router.Key("re_start_ui_control"),1u,[this](std::uint32_t p){Start(p);});
            subscriptions[1]=router.Subscribe(router.Key("re_close_ui_control"),1u,[this](std::uint32_t){Stop();});
            manager.BindEvent(3u,subscriptions[0],router.Key("re_start_ui_control"));
            try{manager.BindEvent(4u,subscriptions[1],router.Key("re_close_ui_control"));}
            catch(...){manager.UnbindEvent(3u,subscriptions[0],router.Key("re_start_ui_control"));throw;}
        }catch(...){Unsubscribe();throw;}
    }
    void Unsubscribe() noexcept{for(auto& h:subscriptions){if(h)(void)router.Unsubscribe(h);h=0u;}}
    void Check(){if(closed || busy || !manager.Token() || system.ReadWord(system.Token()+424u)!=manager.Token())
        throw std::logic_error("Combat manager control owner unavailable");}
    void Start(std::uint32_t payload){
        Check();if(CombatInactive(system.Token()))return;
        actor=joint.DecodeActor(payload);auto lease=actors.Retain(actor);
        if(actors.Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("Combat control actor is not a Player");
        busy=true;struct Guard{Impl& p;~Guard(){p.actor=0u;p.busy=false;}} guard{*this};
        (void)ActorManagerCombatVisuals::Handle(manager.Token(),kPayload,*this);
    }
    void Stop(){Check();busy=true;struct Guard{Impl& p;~Guard(){p.busy=false;}} guard{*this};
        ActorManagerCombatVisuals::ForwardEvent(manager.Token(),*this);}
    EffectPlayback::Handle Handle(std::uint32_t address){
        if(address!=manager.Token()+392u)Unbound();
        return {system.Memory().ReadDword(address),system.Memory().ReadDword(address+4u)};
    }
    std::uint32_t ReadWord(std::uint32_t address) override{
        if(address==kActor+1192u)return actors.Player(actor).RoleData().words[4];
        if(address==manager.Token()+392u || address==manager.Token()+396u)return system.Memory().ReadDword(address);
        Unbound();
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override{
        if(address!=manager.Token()+392u && address!=manager.Token()+396u)Unbound();
        system.Memory().WriteDword(address,value);
    }
    std::uint32_t CombatSystem() override{return system.Token();}
    bool CombatInactive(std::uint32_t token) override{if(token!=system.Token())Unbound();return system.ReadByte(token+516u)!=0u;}
    void HandleExistingEffect(std::uint32_t address,std::uint32_t mode) override{
        if(mode!=1u)Unbound();
        auto h=Handle(address);effects.Release(h,true);
        system.Memory().WriteDword(address,h.id);system.Memory().WriteDword(address+4u,h.system);
    }
    std::uint32_t DialogData(std::uint32_t p) override{if(p!=kPayload || !actor)Unbound();return kActor;}
    ActorManagerEffectHandle CreateEffect(std::uint32_t owner,std::uint32_t name,std::uint32_t position,std::uint32_t mode,std::uint32_t flags) override{
        if(owner!=manager.Token() || position!=ActorManagerCombatVisuals::kPosition || mode!=1u || flags)Unbound();
        const char* value=name==0x8b67a8u?"CA15":name==0x8b67a0u?"CA16":name==0x8b6798u?"CA17":name==0x8b6790u?"CA18":nullptr;
        if(!value)Unbound();
        const auto h=effects.CreateUnpausedAt(value,{0.f,1.f,1.f},1);return {h.id,h.system};
    }
    void ResetTemporaryEffect(ActorManagerEffectHandle& h) override{EffectSystemHandleWords w{h.id,h.owner};EffectHandle::ResetThunk(w);h={w.id,w.system};}
    std::uint32_t CreateText(std::uint32_t literal) override{if(literal!=ActorManagerCombatVisuals::kT1Text)Unbound();return literal;}
    void ReleaseText(std::uint32_t text) override{if(text!=ActorManagerCombatVisuals::kT1Text)Unbound();}
    void SetProperties(std::uint32_t address,std::uint32_t text,std::uint32_t source) override{
        if(text!=ActorManagerCombatVisuals::kT1Text || source!=kActor+724u)Unbound();
        const auto h=Handle(address);if(!effects.Contains(h))return;
        auto lease=std::make_shared<CombatActorRegistry::Lease>(actors.Retain(actor));auto* registry=&actors;const auto id=actor;
        effects.SetLiveTarget(h,"T1",[registry,id,lease]{(void)lease;return registry->Player(id).Cache().Current().position;});
    }
    std::uint32_t ChildPosition(std::uint32_t a) override{if(a!=kActor)Unbound();return kPosition;}
    std::uint32_t ChildMatrix(std::uint32_t a) override{if(a!=kActor)Unbound();return kPosition;}
    void UpdatePosition(std::uint32_t address,std::uint32_t position,std::uint8_t mode) override{
        if(position!=kPosition || mode)Unbound();
        const auto h=Handle(address);
        if(effects.Contains(h))effects.SetPosition(h,actors.Player(actor).Cache().Current().position);
    }
    void UpdateMatrix(std::uint32_t address,std::uint32_t matrix,std::uint8_t mode) override{
        if(matrix!=kPosition || mode)Unbound();
        const auto h=Handle(address);
        if(effects.Contains(h))effects.SetRotation(h,actors.Player(actor).Cache().CurrentSceneModel().RotationDegrees(),false);
    }
    void UpdateOrientation(std::uint32_t address,const std::array<float,3>& angles,std::uint8_t mode) override{
        if(mode!=1u)Unbound();
        const auto h=Handle(address);if(effects.Contains(h))effects.SetRotation(h,angles,true);
    }
    std::uint32_t FinalizeEffect(std::uint32_t address) override{const auto h=Handle(address);return effects.Contains(h)?effects.BeginWaiting(h):0u;}
};
CombatManagerControlEvents::CombatManagerControlEvents(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,
    CombatActorRegistry& a,CombatJointEventOwner& j,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(s,m,a,j,r)){}
CombatManagerControlEvents::~CombatManagerControlEvents(){try{Close();}catch(...){std::terminate();}}
void CombatManagerControlEvents::Close(){auto& p=*impl_;if(p.closed)return;p.Check();p.HandleExistingEffect(p.manager.Token()+392u,1u);
    p.manager.UnbindEvent(3u,p.subscriptions[0],p.router.Key("re_start_ui_control"));
    p.manager.UnbindEvent(4u,p.subscriptions[1],p.router.Key("re_close_ui_control"));
    p.Unsubscribe();p.closed=true;}
}
