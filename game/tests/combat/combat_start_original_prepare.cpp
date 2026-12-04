#include "combat_start_original_prepare.h"
#include "core/combat/system_owner.h"
#include "core/combat/scripts.h"
#include "core/combat/configuration_binding.h"
#include "core/combat/prepare_settings.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"
#include "core/combat/combat_system_manager_aoe_event_owner.h"
#include "core/combat/combat_prepare_event_owner.h"
#include "core/combat/combat_prepare_playback_services.h"
#include "core/scripting/native_script_combat_config.h"
#include <iostream>
#include <stdexcept>
namespace pal4::portable {
struct CombatStartOriginalPrepare::Impl final {
    ChapterCombatSystemOwner& system;CombatActorManagerIdentity& manager;NativeScriptEventRouter& router;
    const CombatFormulaCatalog& formulas;RandomNumberGenerator& random;ChapterCombatScripts scripts{std::clog};
    ChapterCombatConfigurationBinding binding;ChapterCombatPrepareSettings settings;
    CombatPreparePlaybackServices playback;
    std::unique_ptr<CombatSystemManagerAoERuntime> aoe;
    std::unique_ptr<CombatSystemManagerAoEEventOwner> events;
    std::unique_ptr<CombatPrepareEventOwner> prepare;bool closed{};
    Impl(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,EffectPlayback& effects,
        GameplayCrtRandom& crt,const CombatFormulaCatalog& f,RandomNumberGenerator& rng,NativeScriptEventRouter& r)
        :system(s),manager(m),router(r),formulas(f),random(rng),
         binding(dynamic_cast<NativeScriptCombatConfig&>(scripts.Configuration())),settings(scripts,binding),
         playback(m.Token(),effects,crt,settings){
        if(!m.Token() || s.ReadWord(s.Token()+424u)!=m.Token() || &m.Effects()!=&effects)
            throw std::invalid_argument("Combat prepare requires the published manager and its real effect group");
        binding.Bind(system);
    }
    void Close(){
        if(closed)return;
        playback.UnbindCompletion();
        if(prepare){prepare->Close();prepare.reset();}
        if(events){events->Close();events.reset();}
        aoe.reset();binding.Unbind(system);closed=true;
    }
};
CombatStartOriginalPrepare::CombatStartOriginalPrepare(ChapterCombatSystemOwner& s,CombatActorManagerIdentity& m,
    EffectPlayback& effects,GameplayCrtRandom& crt,const CombatFormulaCatalog& formulas,RandomNumberGenerator& rng,
    NativeScriptEventRouter& router):impl_(std::make_unique<Impl>(s,m,effects,crt,formulas,rng,router)){}
CombatStartOriginalPrepare::~CombatStartOriginalPrepare(){try{Close();}catch(...){std::terminate();}}
void CombatStartOriginalPrepare::BindStart(CombatStartOwner& start){
    auto& p=*impl_;if(p.closed || p.prepare || p.aoe || p.events)throw std::logic_error("Combat prepare Start already bound or retired");
    p.aoe=std::make_unique<CombatSystemManagerAoERuntime>(start.Registry(),start.ManagerEvents(),p.formulas,p.random,
        [&p](std::uint32_t token){if(!p.prepare)throw std::logic_error("Combat prepare payload owner absent");return p.prepare->ResolveStartType(token);});
    try{
        p.events=std::make_unique<CombatSystemManagerAoEEventOwner>(start.ManagerEvents().Address(),p.router,*p.aoe);
        p.prepare=std::make_unique<CombatPrepareEventOwner>(p.system.Token(),p.manager.Token(),1u,p.system.Frame(),p.router,
            p.events->StartSubscription(),p.playback);
        p.prepare->BindManagerStorage(p.system.Memory());p.playback.BindCompletion(*p.prepare);
    }catch(...){p.playback.UnbindCompletion();p.prepare.reset();p.events.reset();p.aoe.reset();throw;}
}
void CombatStartOriginalPrepare::Close(){impl_->Close();}
NativeScriptEventRouter& CombatStartOriginalPrepare::Router() noexcept{return impl_->router;}
std::uint32_t CombatStartOriginalPrepare::Subscription() const noexcept{return impl_->prepare?impl_->prepare->Subscription():0u;}
std::uint32_t CombatStartOriginalPrepare::Publish(std::int32_t value){if(!impl_->prepare)throw std::logic_error("Combat prepare is not bound");return impl_->prepare->Publish(value);}
void CombatStartOriginalPrepare::Release(std::uint32_t token){if(!impl_->prepare)throw std::logic_error("Combat prepare is not bound");impl_->prepare->Release(token);}
CombatPreparePlaybackServices& CombatStartOriginalPrepare::Playback(){if(impl_->closed)throw std::logic_error("Combat prepare is retired");return impl_->playback;}
}
