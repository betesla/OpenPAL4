#include "combat_joint_result.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_joint_event_owner.h"
#include <stdexcept>
#include <utility>

struct ChapterCombatJointResult::Impl {
    static constexpr std::uint32_t window=0x2000;
    Presentation view;pal4::portable::ChapterCombatSystemOwner& system;
    pal4::portable::CombatActorRegistry& actors;pal4::portable::CombatAttackActions& actions;
    pal4::portable::ICombatActorEventDispatcher& actorEvents;pal4::NativeScriptEventRouter& router;pal4::portable::CombatJointEventOwner& jointEvents;
    std::uint32_t source{},target{},event{},show{},hide{};
    std::function<void()> disconnect;
    std::pair<std::uint32_t,std::uint32_t> pair{};
    Impl(Presentation u,pal4::portable::ChapterCombatSystemOwner& s,pal4::portable::CombatActorRegistry& a,
        pal4::portable::CombatAttackActions& x,pal4::portable::ICombatActorEventDispatcher& e,pal4::NativeScriptEventRouter& r,pal4::portable::CombatJointEventOwner& j)
        :view(std::move(u)),system(s),actors(a),actions(x),actorEvents(e),router(r),jointEvents(j){}
    void LiveActor(std::uint32_t actor){if(actor)(void)actors.Kind(actor);}
};
ChapterCombatJointResult::ChapterCombatJointResult(Presentation u,pal4::portable::ChapterCombatSystemOwner& s,
    pal4::portable::CombatActorRegistry& a,pal4::portable::CombatAttackActions& x,
    pal4::portable::ICombatActorEventDispatcher& e,pal4::NativeScriptEventRouter& r,pal4::portable::CombatJointEventOwner& j)
    :impl_(std::make_unique<Impl>(std::move(u),s,a,x,e,r,j)){
    const auto& view=impl_->view;
    if(!view.console || !view.presented || !view.showHint || !view.hintVisible)
        throw std::invalid_argument("Combat joint result requires a live presentation");
}
ChapterCombatJointResult::~ChapterCombatJointResult(){try{Unbind();}catch(...){std::terminate();}}
void ChapterCombatJointResult::Bind(){
    auto& p=*impl_;if(p.show||p.hide||!p.view.presented())throw std::logic_error("Combat joint binding requires visible Main");
    try{
        if(p.view.connectClick)p.disconnect=p.view.connectClick([this]{return Click();});
        p.show=p.router.Subscribe(p.router.Key("joint_attack_respond"),2,[this](std::uint32_t payload){
            auto& s=*impl_;if(s.event)throw std::logic_error("Combat joint event reentered");
            const auto decoded=s.jointEvents.Decode(payload);s.pair={decoded.actor,decoded.target};s.LiveActor(s.pair.first);s.LiveActor(s.pair.second);s.event=payload;
            struct Reset{Impl& p;~Reset(){p.event=0;}} reset{s};
            (void)pal4::CombatConsoleWindow::ShowCombatResult(s.view.console,payload,*this);
        });
        p.hide=p.router.Subscribe(p.router.Key("select_join_atk"),2,[this](std::uint32_t payload){
            auto& s=*impl_;if(s.event)throw std::logic_error("Combat joint event reentered");
            if(!s.router.CurrentTypedPayloadOwner() && s.system.Memory().ReadDword(payload)==0u && s.system.Memory().ReadDword(payload+4u)==0u)s.pair={0u,0u};
            else {const auto decoded=s.jointEvents.Decode(payload);s.pair={decoded.actor,decoded.target};}
            s.LiveActor(s.pair.first);s.LiveActor(s.pair.second);s.event=payload;
            struct Reset{Impl& p;~Reset(){p.event=0;}} reset{s};
            (void)pal4::CombatConsoleWindow::HideCombatResult(s.view.console,payload,*this);
        });
    }catch(...){Unbind();throw;}
}
void ChapterCombatJointResult::Unbind(){auto& p=*impl_;if(p.event)throw std::logic_error("Combat joint unbind during dispatch");if(p.show)(void)p.router.Unsubscribe(p.show);if(p.hide)(void)p.router.Unsubscribe(p.hide);p.show=p.hide=0;if(p.disconnect){p.disconnect();p.disconnect={};}}
bool ChapterCombatJointResult::Click(){
    auto& p=*impl_;
    if(!p.show || !p.view.presented())return false;
    return pal4::CombatConsoleWindow::OnCombatResultClick(p.view.console,0u,*this);
}
std::uint32_t ChapterCombatJointResult::ReadWord(std::uint32_t a){
    auto& p=*impl_;const auto console=p.view.console;
    if(a==console+216u)return Impl::window;
    if(a==console+268u)return p.source;
    if(a==console+272u)return p.target;
    if(p.event && a==p.event+4u)return p.pair.second;
    throw std::out_of_range("Combat joint word");
}
void ChapterCombatJointResult::WriteWord(std::uint32_t a,std::uint32_t v){auto& p=*impl_;const auto console=p.view.console;
    if(a==console+268u)p.source=v;else if(a==console+272u)p.target=v;
    else if(a==p.system.Token()+388u || a==p.system.Token()+392u)p.system.WriteWord(a,v);
    else throw std::out_of_range("Combat joint write");}
void ChapterCombatJointResult::SetVisible(std::uint32_t w,bool v){if(w!=Impl::window)throw std::invalid_argument("Combat joint window");impl_->view.showHint(v);}
std::uint32_t ChapterCombatJointResult::ActorFromEvent(std::uint32_t e){auto& p=*impl_;if(!p.event||e!=p.event)throw std::invalid_argument("Combat joint event");return p.pair.first;}
std::uint32_t ChapterCombatJointResult::CombatSystem(){return impl_->system.Token();}
bool ChapterCombatJointResult::IsVisible(std::uint32_t w,bool recursive){if(w!=Impl::window)throw std::invalid_argument("Combat joint window");return impl_->view.hintVisible(recursive);}
std::uint32_t ChapterCombatJointResult::ActorManager(){return impl_->system.ReadWord(impl_->system.Token()+396u);}
std::uint32_t ChapterCombatJointResult::CreateCombatAction(std::uint32_t a,std::uint32_t b,std::uint32_t mode){if(mode!=1)throw std::invalid_argument("Combat joint action mode");return impl_->actions.CreateJointAttack(a,b);}
void ChapterCombatJointResult::RegisterCombatAction(std::uint32_t manager,std::uint32_t task){
    if(!manager||manager!=ActorManager()){
        if(task)impl_->actions.DiscardJointAttackTask(task);
        throw std::invalid_argument("Combat joint manager");
    }
    impl_->actions.RegisterJointAttackTask(task);
}
std::uint32_t ChapterCombatJointResult::CompleteCombatResult(std::uint32_t actor,std::uint32_t target){return impl_->actorEvents.DispatchActorEvent("ae_joint_attack",actor,target);}
std::uint8_t ChapterCombatJointResult::DispatchSelectJoinAttack(std::uint32_t source,std::uint32_t target,std::uint32_t mode){
    auto& p=*impl_;if(mode!=1)throw std::logic_error("Combat joint selection route");p.LiveActor(source);p.LiveActor(target);
    return static_cast<std::uint8_t>(p.jointEvents.EmitSelectJoin(source,target));
}
