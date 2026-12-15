#include "main_input.h"
#include "ui_frame_manager.h"
#include "combat_player_ready.h"
#include "core/combat/combat_action_lifecycle.h"
#include "core/characters/actor_facet_event_record.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_system_manager_events.h"
#include <algorithm>
#include <stdexcept>
#include <vector>
namespace {
class Cursor final:public pal4::ICombatConsoleActorIterator {
    std::vector<std::uint32_t> items_;std::size_t index_{};
public:
    explicit Cursor(std::vector<std::uint32_t> items):items_(std::move(items)){}
    bool AtEnd()override{return index_==items_.size();}
    std::uint32_t Current()override{return items_.at(index_);}
    void Advance()override{if(AtEnd())throw std::out_of_range("Combat input iterator");++index_;}
};
}
std::function<std::uint32_t(std::uint32_t)> MakeCombatUiActorDecoder(
    pal4::portable::CombatActorActionEvents& action,pal4::portable::ChapterCombatStatsActors& stats,pal4::portable::CombatJointEventOwner& joint){
    return [&action,&stats,&joint](std::uint32_t token){
        if(action.OwnsCurrentPayload(token))return action.Actor(token);
        if(stats.OwnsCurrentPayload(token))return stats.DecodeActorIdentity(token);
        if(joint.OwnsActor(token))return joint.DecodeActor(token);
        throw std::invalid_argument("foreign or expired Combat UI actor event");
    };
}
struct ChapterCombatMainInput::Impl {
    ChapterUiFrameManager& ui;pal4::portable::ChapterCombatSystemOwner& system;
    pal4::portable::CombatStartOwner& start;pal4::portable::CombatTargetCommandOwner& target;
    pal4::NativeScriptEventRouter& router;pal4::portable::ICombatActorEventDispatcher& actorEvents;pal4::ICombatConsoleResultRuntime& result;
    pal4::portable::CombatJointEventOwner& joint;
    struct Repeat;
    std::unique_ptr<Repeat> repeat;
    Impl(ChapterUiFrameManager& u,pal4::portable::ChapterCombatSystemOwner& s,pal4::portable::CombatStartOwner& a,
        pal4::portable::CombatTargetCommandOwner& t,pal4::NativeScriptEventRouter& r,pal4::portable::ICombatActorEventDispatcher& e,pal4::ICombatConsoleResultRuntime& j,pal4::portable::CombatJointEventOwner& owner)
        :ui(u),system(s),start(a),target(t),router(r),actorEvents(e),result(j),joint(owner){}
    void CheckSystem(std::uint32_t value)const{if(value!=system.Token())throw std::invalid_argument("foreign Combat input system");}
    pal4::portable::CombatStageEntry& Stage()const{auto* value=start.StageEntry();if(!value)throw std::logic_error("Combat input requires live stage");return *value;}
};
struct ChapterCombatMainInput::Impl::Repeat final:pal4::ICombatActionLifecycleRuntime {
    static constexpr std::uint32_t owner=0x70000000u,manager=0x70000100u,router_token=1u;
    Impl& p;ChapterCombatPlayerReady& ready;pal4::portable::CombatAttackActions& actions;
    std::uint32_t repeat_subscription{},stop_subscription{},payload{};bool busy{};
    Repeat(Impl& parent,ChapterCombatPlayerReady& r,pal4::portable::CombatAttackActions& a):p(parent),ready(r),actions(a){
        try{
            repeat_subscription=p.router.Subscribe(p.router.Key("repeat_action"),2u,[this](auto event){Handle(event);});
            stop_subscription=p.router.Subscribe(p.router.Key("stop_select_target"),2u,[this](auto){p.target.StopSelection(p.system);});
        }catch(...){if(repeat_subscription)(void)p.router.Unsubscribe(repeat_subscription);throw;}
    }
    ~Repeat(){if(busy)std::terminate();if(stop_subscription)(void)p.router.Unsubscribe(stop_subscription);if(repeat_subscription)(void)p.router.Unsubscribe(repeat_subscription);}
    void Handle(std::uint32_t event){
        if(busy)throw std::logic_error("Combat repeat event reentered");
        const auto input=p.ui.Memory().ReadDword(event);(void)p.ui.Memory().ReadDword(input+16u);
        busy=true;payload=event;struct Guard{Repeat& r;~Guard(){r.payload=0;r.busy=false;}} guard{*this};
        pal4::CombatActionLifecycle::ProcessFinal(owner,event,*this);
    }
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==owner+64u)return ready.ReadyActor();
        if(a==owner+68u)return ready.ControlActor();
        const auto actor=ready.ReadyActor();if(actor && a==actor+804u)return p.start.Registry().Kind(actor)==pal4::portable::CombatActorKind::player?1u:2u;
        throw std::out_of_range("Combat repeat word");
    }
    std::uint8_t ReadByte(std::uint32_t a)override{if(a!=owner+72u)throw std::out_of_range("Combat repeat byte");return ready.ControlStarted()?1u:0u;}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{
        if(a==p.system.Token()+508u){p.system.WriteWord(a,v);return;}
        if((a==owner+64u || a==owner+68u) && v==0u && !ready.ControlStarted() && !ready.ReadyActor() && !ready.ControlActor())return;
        throw std::invalid_argument("Combat repeat word write");
    }
    void WriteByte(std::uint32_t a,std::uint8_t v)override{if(a!=owner+72u || v)throw std::invalid_argument("Combat repeat byte write");ready.ResetControl();}
    std::uint32_t ActorFromFacet(std::uint32_t)override{throw std::logic_error("repeat does not resolve facets");}
    std::uint32_t ActorManager()override{return manager;}
    std::uint32_t CreateActorIterator(std::uint32_t)override{throw std::logic_error("repeat does not iterate actors");}
    bool IteratorAtEnd(std::uint32_t)override{throw std::logic_error("repeat does not iterate actors");}
    std::uint32_t IteratorCurrent(std::uint32_t)override{throw std::logic_error("repeat does not iterate actors");}
    void IteratorAdvance(std::uint32_t)override{throw std::logic_error("repeat does not iterate actors");}
    std::uint8_t DestroyIterator(std::uint32_t)override{throw std::logic_error("repeat does not iterate actors");}
    bool CheckStateThree(std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    bool IsStateZero(std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    std::int32_t ActorSlot(std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    bool IsActorReady(std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    void SetActorState(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    void FinalizeActor(std::uint32_t)override{throw std::logic_error("repeat does not substitute actors");}
    void InitializeEffects(std::uint32_t,std::int32_t)override{throw std::logic_error("repeat does not substitute actors");}
    std::uint32_t GetOwnedChild(std::uint32_t actor)override{return actions.OwnedChild(actor);}
    std::uint32_t CreateFollowupTask(std::uint32_t child,std::uint32_t actor)override{
        if(child!=actions.OwnedChild(actor))throw std::invalid_argument("stale Combat repeat child");
        return actions.CreateRepeatFollowup(actor);
    }
    void RegisterTask(std::uint32_t q,std::uint32_t task)override{if(q!=manager+96u)throw std::invalid_argument("Combat repeat queue");(void)actions.RegisterRepeatFollowup(task);}
    void ResetActionComponent(std::uint32_t facet)override{
        const auto actor=ready.ReadyActor();if(!actor || facet!=actor+716u)throw std::invalid_argument("Combat repeat facet");p.start.ManagerEvents().SetProgress(actor,0.f);
    }
    std::uint32_t ScriptEventRouter()override{return router_token;}
    void DispatchEvent(std::uint32_t router,std::uint32_t key,std::uint32_t event,std::uint32_t mode)override{
        if(router!=router_token || event!=payload || mode!=1u)throw std::invalid_argument("Combat repeat close route");
        if(key==0x8b8b78u)(void)p.router.Dispatch("stop_select_target",event);
        else if(key==0x8b62d8u)(void)p.router.Dispatch("re_close_ui_control",event);
        else throw std::invalid_argument("Combat repeat close event");
    }
    std::uint32_t CombatSystem()override{return p.system.Token();}
    bool IsCombatStateEnding(std::uint32_t s)override{if(s!=p.system.Token())throw std::invalid_argument("Combat repeat system");const auto state=p.system.ReadWord(s+508u);return state==4u || state==5u;}
};
ChapterCombatMainInput::ChapterCombatMainInput(ChapterUiFrameManager& u,pal4::portable::ChapterCombatSystemOwner& s,
    pal4::portable::CombatStartOwner& a,pal4::portable::CombatTargetCommandOwner& t,pal4::NativeScriptEventRouter& r,
    pal4::portable::ICombatActorEventDispatcher& e,pal4::ICombatConsoleResultRuntime& j,pal4::portable::CombatJointEventOwner& joint):impl_(std::make_unique<Impl>(u,s,a,t,r,e,j,joint)){}
ChapterCombatMainInput::~ChapterCombatMainInput()=default;
void ChapterCombatMainInput::BindRepeatAction(ChapterCombatPlayerReady& ready,pal4::portable::CombatAttackActions& actions){
    if(impl_->repeat)throw std::logic_error("Combat repeat already bound");
    if(!ready.Uses(impl_->start,impl_->system,impl_->router) || !actions.Uses(impl_->start.Registry(),impl_->system,impl_->router))
        throw std::invalid_argument("foreign Combat repeat owners");
    impl_->repeat=std::make_unique<Impl::Repeat>(*impl_,ready,actions);
}
void ChapterCombatMainInput::UnbindRepeatAction(){impl_->repeat.reset();}
std::uint32_t ChapterCombatMainInput::ReadWord(std::uint32_t address){return impl_->ui.Memory().ReadDword(address);}
void ChapterCombatMainInput::DispatchInputEvent(std::string_view name,std::uint32_t event,std::uint32_t mode){
    if(name!="repeat_action" || mode!=1u)throw std::invalid_argument("Combat repeat input route");
    if(!impl_->repeat)throw std::logic_error("Combat repeat action input owner is not bound");
    auto& memory=impl_->ui.Memory();const auto record=memory.Allocate(4u);
    struct Guard{pal4::portable::ObjectMemory& memory;std::uint32_t record;~Guard(){(void)memory.Free(record);}} guard{memory,record};
    memory.WriteDword(record,event);(void)impl_->router.Dispatch(name,record);
}
void ChapterCombatMainInput::DispatchActorEvent(std::string_view name,std::uint32_t actor,std::uint32_t mode){
    if(name!="re_substitute" || mode!=1u || impl_->start.Registry().Kind(actor)!=pal4::portable::CombatActorKind::player)
        throw std::invalid_argument("Combat substitute input route");
    if(!impl_->repeat)throw std::logic_error("Combat substitution input owner is not bound");
    (void)impl_->start.Substitute(actor);
}
pal4::ICombatConsoleResultRuntime& ChapterCombatMainInput::ResultRuntime(){return impl_->result;}
std::unique_ptr<pal4::ICombatConsoleActorIterator> ChapterCombatMainInput::RoleActors(){const auto& actors=impl_->Stage().PlayerStage();return std::make_unique<Cursor>(std::vector<std::uint32_t>(actors.begin(),actors.end()));}
std::uint32_t ChapterCombatMainInput::CombatSystem(){return impl_->system.Token();}
void ChapterCombatMainInput::StartCombat(std::uint32_t value){impl_->CheckSystem(value);impl_->target.RestartUiControl(impl_->system,impl_->joint);}
void ChapterCombatMainInput::ConfirmCombat(std::uint32_t value){impl_->CheckSystem(value);if(impl_->target.Active())impl_->target.Confirm();}
std::uint32_t ChapterCombatMainInput::CurrentTarget(std::uint32_t value){impl_->CheckSystem(value);return impl_->target.CurrentTarget();}
std::unique_ptr<pal4::ICombatConsoleActorIterator> ChapterCombatMainInput::TargetCandidates(std::uint32_t current){
    if(current!=impl_->target.CurrentTarget())throw std::invalid_argument("stale Combat target");
    return std::make_unique<Cursor>(impl_->target.Candidates());
}
bool ChapterCombatMainInput::IsValidTarget(std::uint32_t value,std::uint32_t actor){impl_->CheckSystem(value);return impl_->target.IsValidTarget(actor);}
std::int32_t ChapterCombatMainInput::ActorOrder(std::uint32_t actor){
    auto& p=*impl_;if(p.start.Registry().Kind(actor)==pal4::portable::CombatActorKind::monster)return static_cast<std::int32_t>(p.start.Registry().Monster(actor).Slot());
    for(const auto& entry:p.start.Roster().Players())if(entry.actor==actor)return static_cast<std::int32_t>(entry.position);
    throw std::invalid_argument("Combat input Player absent from roster");
}
void ChapterCombatMainInput::SelectTarget(std::uint32_t value,std::uint32_t actor){impl_->CheckSystem(value);impl_->target.Select(actor);}
