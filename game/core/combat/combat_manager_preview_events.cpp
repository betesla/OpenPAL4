#include "core/combat/combat_manager_preview_events.h"
#include "core/combat/system_owner.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/effects/effect_playback.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/characters/actor_manager_combat_preview.h"
#include "core/effects/effect_handle.h"
#include "core/scripting/native_script_event_router.h"
#include <array>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kActor=0x1000u,kPayload=0x2000u,kPosition=0x4000u;
[[noreturn]] void Unbound(){throw std::logic_error("unsupported Combat manager preview event");}
}
struct CombatManagerPreviewEvents::Impl final : IActorManagerCombatPreviewRuntime {
    ChapterCombatSystemOwner& system;CombatActorRegistry& actors;ChapterCombatStatsActors& stats;
    EffectPlayback& effects;NativeScriptEventRouter& router;
    std::array<std::uint32_t,4> subscriptions{};std::uint32_t current{},manager{};bool busy{},closed{};
    CombatActorManagerIdentity* identity{};
    static constexpr std::array<std::uint32_t,4> indices{8u,9u,6u,7u};
    static constexpr std::array<const char*,4> names{"ae_fleed","me_join_stage","ae_critical_attack","ae_fend_offed"};
    Impl(ChapterCombatSystemOwner& s,CombatActorRegistry& a,ChapterCombatStatsActors& t,EffectPlayback& e,NativeScriptEventRouter& r)
        :system(s),actors(a),stats(t),effects(e),router(r) {
        manager=system.ReadWord(system.Token()+424u);
        if(!manager)throw std::logic_error("Combat manager preview requires the live System+424 owner");
        try {
            subscriptions[0]=router.Subscribe(router.Key("ae_fleed"),1u,[this](std::uint32_t p){Invoke(p,0u);});
            subscriptions[1]=router.Subscribe(router.Key("me_join_stage"),1u,[this](std::uint32_t p){Invoke(p,1u);});
            subscriptions[2]=router.Subscribe(router.Key("ae_critical_attack"),1u,[this](std::uint32_t p){Invoke(p,2u);});
            subscriptions[3]=router.Subscribe(router.Key("ae_fend_offed"),1u,[this](std::uint32_t p){Invoke(p,3u);});
        } catch(...) {Unsubscribe();throw;}
    }
    void Unsubscribe() noexcept {for(auto& h:subscriptions){if(h)(void)router.Unsubscribe(h);h=0u;}}
    void BindIdentity(CombatActorManagerIdentity& value){
        if(identity || value.Token()!=manager)throw std::invalid_argument("foreign Combat preview identity");
        std::size_t bound{};
        try{for(;bound<indices.size();++bound)value.BindEvent(indices[bound],subscriptions[bound],router.Key(names[bound]));}
        catch(...){while(bound){--bound;value.UnbindEvent(indices[bound],subscriptions[bound],router.Key(names[bound]));}throw;}
        identity=&value;
    }
    void Invoke(std::uint32_t payload,std::uint32_t kind){
        if(closed || busy)throw std::logic_error("Combat manager preview reentered or closed");
        if(CombatInactive(system.Token()) || (kind==1u && !CombatStateActive(system.Token())))return;
        const auto id=kind==1u?payload:kind>=2u?stats.Target(payload):stats.Actor(payload);
        auto lease=actors.Retain(id);current=id;busy=true;
        struct Guard{Impl& value;~Guard(){value.current=0u;value.busy=false;}} guard{*this};
        if(system.ReadWord(system.Token()+424u)!=manager)throw std::logic_error("Combat manager preview owner changed");
        switch(kind){
        case 0u:(void)ActorManagerCombatPreview::HandleEff6(manager,kPayload,*this);break;
        case 1u:(void)ActorManagerCombatPreview::HandleEff7(manager,kPayload,*this);break;
        case 2u:(void)ActorManagerCombatPreview::HandleEff3(manager,kPayload,*this);break;
        case 3u:(void)ActorManagerCombatPreview::HandleEff4(manager,kPayload,*this);break;
        default:Unbound();
        }
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==kActor+804u)return actors.Kind(current)==CombatActorKind::player?1u:2u;
        if(address==kPayload+4u)return kActor;
        Unbound();
    }
    std::uint32_t CombatSystem() override{return system.Token();}
    bool CombatInactive(std::uint32_t token) override {
        if(token!=system.Token())Unbound();
        return system.ReadByte(token+516u)!=0u;
    }
    bool CombatStateActive(std::uint32_t token) override {
        if(token!=system.Token())Unbound();
        const auto phase=system.ReadWord(token+508u);return phase>=2u && phase<=5u;
    }
    std::uint32_t DialogData(std::uint32_t payload) override {if(payload!=kPayload || !current)Unbound();return kActor;}
    ActorManagerEffectHandle CreateEffect(std::uint32_t owner,std::uint32_t name,std::uint32_t position,std::uint32_t mode,std::uint32_t flags) override {
        if(owner!=manager || position!=ActorManagerCombatPreview::kPosition || mode!=1u || flags)Unbound();
        const char* resource=name==ActorManagerCombatPreview::kEFF6?"EFF6":name==ActorManagerCombatPreview::kEFF7?"EFF7":
            name==ActorManagerCombatPreview::kEFF3?"EFF3":name==ActorManagerCombatPreview::kEFF4?"EFF4":nullptr;
        if(!resource)Unbound();
        const auto h=effects.CreateUnpausedAt(resource,{0.f,1.f,1.f},1);return {h.id,h.system};
    }
    bool NeedsUpdate(const ActorManagerEffectHandle& h) override{return effects.Contains({h.id,h.owner});}
    std::uint32_t CreateText(std::uint32_t) override{Unbound();}
    void ReleaseText(std::uint32_t) override{Unbound();}
    void SetProperties(const ActorManagerEffectHandle&,std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t ChildPosition(std::uint32_t actor) override{if(actor!=kActor)Unbound();return kPosition;}
    std::uint32_t ChildMatrix(std::uint32_t actor) override{if(actor!=kActor)Unbound();return kPosition;}
    void UpdatePosition(const ActorManagerEffectHandle& h,std::uint32_t pos,std::uint8_t mode) override{
        if(pos!=kPosition || mode)Unbound();
        const auto value=actors.Kind(current)==CombatActorKind::player?actors.Player(current).Cache().Current().position:
            actors.Monster(current).ModelBinding().View().position;
        if(effects.Contains({h.id,h.owner}))effects.SetPosition({h.id,h.owner},value);
    }
    void UpdateMatrix(const ActorManagerEffectHandle& h,std::uint32_t matrix,std::uint8_t mode) override{
        if(matrix!=kPosition || mode)Unbound();
        const auto rotation=actors.Kind(current)==CombatActorKind::player?actors.Player(current).Cache().CurrentSceneModel().RotationDegrees():
            actors.Monster(current).ModelBinding().SceneModel().RotationDegrees();
        if(effects.Contains({h.id,h.owner}))effects.SetRotation({h.id,h.owner},rotation,false);
    }
    void UpdateOrientation(const ActorManagerEffectHandle&,const std::array<float,3>&,std::uint8_t) override{Unbound();}
    void FinalizeEffect(const ActorManagerEffectHandle& h) override{if(effects.Contains({h.id,h.owner}))(void)effects.BeginWaiting({h.id,h.owner});}
    void ResetTemporaryEffect(ActorManagerEffectHandle& h) override{EffectSystemHandleWords words{h.id,h.owner};EffectHandle::ResetThunk(words);h={words.id,words.system};}
};
CombatManagerPreviewEvents::CombatManagerPreviewEvents(ChapterCombatSystemOwner& s,CombatActorRegistry& a,
    ChapterCombatStatsActors& t,EffectPlayback& e,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(s,a,t,e,r)){}
void CombatManagerPreviewEvents::BindManagerIdentity(CombatActorManagerIdentity& manager){impl_->BindIdentity(manager);}
CombatManagerPreviewEvents::~CombatManagerPreviewEvents(){try{Close();}catch(...){std::terminate();}}
void CombatManagerPreviewEvents::Close(){if(impl_->closed)return;if(impl_->busy)throw std::logic_error("Combat preview close during dispatch");
    if(impl_->identity)for(std::size_t i=0;i<Impl::indices.size();++i)
        impl_->identity->UnbindEvent(Impl::indices[i],impl_->subscriptions[i],impl_->router.Key(Impl::names[i]));
    impl_->Unsubscribe();impl_->closed=true;}
}
