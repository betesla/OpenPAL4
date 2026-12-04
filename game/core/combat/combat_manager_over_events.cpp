#include "core/combat/combat_manager_over_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_prepare_playback_services.h"
#include "core/characters/actor_manager_combat_prepare.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>
namespace pal4::portable {
namespace {[[noreturn]] void Unbound(){throw std::logic_error("unsupported Combat over effect operation");}}
struct CombatManagerOverEvents::Impl final:IActorManagerCombatPrepareRuntime {
    ChapterCombatSystemOwner& system;CombatActorManagerIdentity& manager;CombatPreparePlaybackServices& effects;
    NativeScriptEventRouter& router;std::uint32_t subscription{},payload{};bool busy{},closed{};
    Impl(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,CombatPreparePlaybackServices& e,NativeScriptEventRouter& r)
        :system(s),manager(m),effects(e),router(r){
        if(!manager.Token() || system.ReadWord(system.Token()+424u)!=manager.Token())throw std::invalid_argument("foreign Combat over manager");
        subscription=router.Subscribe(router.Key("combat_over"),1u,[this](std::uint32_t p){Handle(p);});
        try{manager.BindEvent(2u,subscription,router.Key("combat_over"));}
        catch(...){(void)router.Unsubscribe(subscription);throw;}
    }
    void Handle(std::uint32_t p){
        if(closed || busy || system.ReadWord(system.Token()+424u)!=manager.Token())throw std::logic_error("Combat over owner unavailable");
        if(!CombatInactive(system.Token()))(void)system.Memory().ReadDword(p);
        payload=p;busy=true;struct Guard{Impl& x;~Guard(){x.payload=0u;x.busy=false;}} guard{*this};
        (void)ActorManagerCombatPrepare::HandleTypeOne(manager.Token(),p,*this);
    }
    std::uint32_t ReadWord(std::uint32_t address) override{if(address!=payload || !payload)Unbound();return system.Memory().ReadDword(address);}
    void WriteWord(std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t CombatSystem() override{return system.Token();}
    bool CombatInactive(std::uint32_t token) override{if(token!=system.Token())Unbound();return system.ReadByte(token+516u)!=0u;}
    ActorManagerEffectHandle CreateEffect(std::uint32_t owner,std::uint32_t name,std::uint32_t position,std::uint32_t mode,std::uint32_t flags) override{
        if(owner!=manager.Token())Unbound();
        return effects.CreateEffect(owner,name,position,mode,flags);
    }
    void ResetTemporaryEffect(ActorManagerEffectHandle& h) override{effects.ResetTemporaryEffect(h);}
    std::uint32_t CreateText(std::uint32_t) override{Unbound();}
    void ReleaseText(std::uint32_t) override{Unbound();}
    std::uint32_t RandomIndex(std::uint32_t) override{Unbound();}
    bool EffectStillActive(std::uint32_t) override{Unbound();}
    std::uint32_t EventRouter() override{Unbound();}
    std::uint32_t DispatchAddress(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t DispatchByte(std::uint32_t,std::uint32_t,std::uint8_t,std::uint32_t) override{Unbound();}
};
CombatManagerOverEvents::CombatManagerOverEvents(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,
    CombatPreparePlaybackServices& e,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(s,m,e,r)){}
CombatManagerOverEvents::~CombatManagerOverEvents(){try{Close();}catch(...){std::terminate();}}
void CombatManagerOverEvents::Close(){auto& p=*impl_;if(p.closed)return;if(p.busy)throw std::logic_error("Combat over close during dispatch");
    p.manager.UnbindEvent(2u,p.subscription,p.router.Key("combat_over"));
    if(p.subscription && !p.router.Unsubscribe(p.subscription))throw std::logic_error("Combat over subscription retired externally");
    p.subscription=0u;p.closed=true;}
}
