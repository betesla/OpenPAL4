#include "core/combat/combat_action_controller.h"

#include "core/combat/combat_action_console_window_actions.h"
#include "core/combat/combat_action_console_window.h"
#include "core/combat/combat_action_console_window_events.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_target_command_owner.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::array<std::string_view,6> controls{
    "BtnAttack","BtnDefend","BtnStunt","BtnMagic","BtnArticle","BtnFlee"};
}
bool HandleCombatActionTargetKey(CombatTargetCommandOwner& targets,ChapterCombatSystemOwner& system,
                                 CombatJointEventOwner& joint,std::uint32_t key) {
    if(!targets.Active())return false;
    if(key==28u)targets.Confirm();
    else if(key==1u)targets.RestartUiControl(system,joint);
    else if(key==200u || key==203u || key==205u || key==208u){
        auto candidates=targets.Candidates();
        std::erase_if(candidates,[&](auto actor){return !targets.IsValidTarget(actor);});
        if(!candidates.empty()){
            const auto current=std::find(candidates.begin(),candidates.end(),targets.CurrentTarget());
            if(current==candidates.end())targets.Select(candidates.front());
            else {
                const auto index=static_cast<std::size_t>(current-candidates.begin());
                const bool previous=key==205u || key==208u;
                const auto step=previous?candidates.size()-1u:1u;
                targets.Select(candidates[(index+step)%candidates.size()]);
            }
        }
    }else return false;
    return true;
}

struct CombatActionController::Impl final : ICombatActionDialogRuntime {
    static constexpr std::uint32_t window=0x1000,frame=0x2000;
    NativeScriptEventRouter& router;
    CombatActorRegistry& actors;
    CombatJointEventOwner& joint;
    CombatCommandSelection& commands;
    CombatActionControllerBindings bindings;
    std::array<std::uint32_t,CombatActionConsoleWindowEvents::kBindingCount> subscriptions{};
    CombatActorRegistry::Lease lease;
    std::uint32_t actor{};
    unsigned selected{};
    bool closed{},shown{};

    Impl(NativeScriptEventRouter& events,CombatActorRegistry& registry,CombatJointEventOwner& payloads,
         CombatCommandSelection& command,CombatActionControllerBindings callbacks)
        :router(events),actors(registry),joint(payloads),commands(command),bindings(std::move(callbacks)) {
        if(!bindings.show || !bindings.enable_attack || !bindings.tutorial ||
           !bindings.can_attack || !bindings.target_key)
            throw std::invalid_argument("Combat Action requires presentation, player permission and target input");
        try {
            std::size_t i=0;
            for(const auto& binding:CombatActionConsoleWindowEvents::Bindings()){
                subscriptions.at(i++)=router.Subscribe(router.Key(binding.key),2u,[this,method=binding.callback](auto payload){
                    if(method!=0x541570u){ (void)CombatActionConsoleWindowActions::HideDialog(window,*this);return; }
                    if(!joint.OwnsActor(payload))throw std::invalid_argument("foreign Combat Action player payload");
                    try {CombatActionConsoleWindowActions::ShowDialog(window,payload,*this);}
                    catch(...) {(void)CombatActionConsoleWindowActions::HideDialog(window,*this);throw;}
                });
            }
        } catch(...) {Unsubscribe();throw;}
    }
    ~Impl() override {Unsubscribe();}
    void Unsubscribe() noexcept {
        for(auto& subscription:subscriptions) {
            if(subscription)(void)router.Unsubscribe(subscription);
            subscription=0;
        }
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address!=window+0x58u)throw std::logic_error("Combat Action player slot");
        if(value)lease=actors.Retain(value);
        else lease.Reset();
        actor=value;
    }
    std::uint32_t DialogDataFromParam(std::uint32_t payload) override {
        const auto id=joint.DecodeActor(payload);
        if(actors.Kind(id)!=CombatActorKind::player)throw std::invalid_argument("Combat Action actor is not a Player");
        return id;
    }
    std::uint32_t UpdateVisibility(std::uint32_t owner,std::uint32_t context,std::uint32_t visible) override {
        if(owner!=window || context!=actor)throw std::logic_error("Combat Action visibility context");
        if(visible){
            selected=0;
            while(selected<controls.size() && !Enabled(selected))++selected;
            RefreshCommands();
        }
        if(shown!=bool(visible)) {
            shown=visible!=0;
            bindings.show(shown);
        }
        return 0;
    }
    std::uint32_t FrameManager() override {return frame;}
    void ShowTutorial(std::uint32_t owner,std::uint32_t index) override {
        if(owner!=frame)throw std::logic_error("Combat Action tutorial context");
        bindings.tutorial(index);
    }
    bool Enabled(unsigned index)const {
        if(!actor || index>=controls.size())return false;
        if(index==0)return bindings.can_attack(actor);
        return bindings.enable_command && bindings.enable_command(controls[index],actor);
    }
    void RefreshCommands(){
        if(bindings.present_command){
            for(unsigned i=0;i<controls.size();++i)
                bindings.present_command(controls[i],Enabled(i),i==selected);
        }else bindings.enable_attack(Enabled(0));
    }
    bool Activate(unsigned index) {
        if(!shown || !Enabled(index))return false;
        selected=index;
        RefreshCommands();
        switch(index){
        case 0: commands.DispatchAttack(actor);break;
        case 1: commands.DispatchDefend(actor);break;
        case 5: commands.DispatchFlee(actor);break;
        default:
            return bindings.open_selector && bindings.open_selector(controls[index],actor);
        }
        return true;
    }
};

CombatActionController::CombatActionController(NativeScriptEventRouter& router,CombatActorRegistry& actors,
    CombatJointEventOwner& joint,CombatCommandSelection& commands,CombatActionControllerBindings bindings)
    :impl_(std::make_unique<Impl>(router,actors,joint,commands,std::move(bindings))) {}
CombatActionController::~CombatActionController(){try{Close();}catch(...){std::terminate();}}
void CombatActionController::Close(){
    auto& p=*impl_;
    if(p.closed)return;
    p.closed=true;
    p.Unsubscribe();
    (void)CombatActionConsoleWindowActions::HideDialog(Impl::window,p);
}
std::optional<std::uint32_t> CombatActionController::CurrentActor() const noexcept {
    if(impl_->actor)return impl_->actor;
    return std::nullopt;
}
bool CombatActionController::Pointer(const ControlPointerEvent& event) {
    if(impl_->closed || !impl_->shown || event.kind!=ControlPointerEvent::Kind::activate)return false;
    const auto found=std::find(controls.begin(),controls.end(),event.control);
    return found!=controls.end() && impl_->Activate(static_cast<unsigned>(found-controls.begin()));
}
bool CombatActionController::Key(std::uint32_t key) {
    if(impl_->closed)return false;
    if(!impl_->shown)return impl_->bindings.target_key(key);
    if(key==28u)return impl_->Activate(impl_->selected);
    constexpr std::array<unsigned,6> direct{0,4,3,2,1,5};
    if(key>=2u && key<=7u)return impl_->Activate(direct[key-2u]);
    unsigned direction{};
    switch(key){
    case 203u:direction=4;break;
    case 205u:direction=8;break;
    case 200u:direction=12;break;
    case 208u:direction=16;break;
    default:return false;
    }
    const auto next=CombatActionConsoleWindow::NavigationNeighbor(impl_->selected,direction);
    if(impl_->Enabled(next)){
        impl_->selected=next;
        impl_->RefreshCommands();
    }
    return true;
}
}
