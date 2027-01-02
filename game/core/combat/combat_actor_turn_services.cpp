#include "core/combat/combat_actor_turn_services.h"
#include "core/characters/actor_manager_combat_event.h"
#include "core/characters/actor_manager_facet_action_events.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"
#include "core/combat/quick_end.h"
#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatActorTurnServices::Impl final:pal4::IActorManagerPlayerFacetActionEventRuntime {
    CombatActorRegistry& actors;CombatSystemManagerEvents& manager;ChapterCombatSystemOwner& system;
    CombatActorStartMotion& motion;CombatSystemManagerAoERuntime& rates;CombatJointEventOwner& events;
    ICombatTurnStateRuntime& state;ICombatTurnStateRuntime* monster_state;
    ICombatQuickEndFled* player_fled;
    std::function<void(std::uint32_t)> pending_monster_record;
    std::uint32_t actor{},image{};bool busy{};
    Impl(CombatActorRegistry& a,CombatSystemManagerEvents& m,ChapterCombatSystemOwner& s,
         CombatActorStartMotion& x,CombatSystemManagerAoERuntime& r,CombatJointEventOwner& e,
         ICombatTurnStateRuntime& t,ICombatTurnStateRuntime* mt,ICombatQuickEndFled* fled,
         std::function<void(std::uint32_t)> pending)
        :actors(a),manager(m),system(s),motion(x),rates(r),events(e),state(t),monster_state(mt),player_fled(fled),
         pending_monster_record(std::move(pending)){}
    enum class Operation { progress, start_turn };
    struct Scope{Impl& p;CombatActorRegistry::Lease lease;
        Scope(Impl& p,std::uint32_t a,Operation op):p(p),lease(p.actors.Retain(a)){
            if(p.busy)throw std::logic_error("Combat turn reentered");
            // A delayed action-end can still address the outgoing actor's facet.
            // MovedAtActionSequence checks its live slot before any stage access.
            p.image=op==Operation::progress?p.motion.RegisteredImage(a):p.motion.ActorImage(a);
            p.actor=a;p.busy=true;
        }
        ~Scope(){p.actor=p.image=0;p.busy=false;}};
    void Actor(std::uint32_t a)const{if(!busy||a!=image)throw std::invalid_argument("foreign Combat turn actor");}
    void Facet(std::uint32_t f)const{if(!busy||f!=image+716u)throw std::invalid_argument("foreign Combat turn facet");}
    std::int32_t ActorStateSlot20(std::uint32_t a)override{Actor(a);const auto word=actors.Kind(actor)==CombatActorKind::player?
        actors.Player(actor).CurrentPropertyWord(82u):actors.Monster(actor).CurrentPropertyWord(82u);return std::bit_cast<std::int32_t>(word);}
    void SetProperty2(std::uint32_t f,std::int32_t value)override{
        Facet(f);
        (void)motion.ActorImage(actor); // An in-range slot must still have a live binding.
        manager.SetProgress(actor,std::bit_cast<float>(value));
    }
    std::uint32_t Dispatch(std::string_view name,std::uint32_t a,std::uint32_t mode)override{
        Actor(a);if(mode==3u && (name=="re_moved_at_action_sequence"||name=="me_moved_at_action_sequence"))return events.EmitActionProgress(actor);
        if(mode==1u && name=="re_can_take_action" && actors.Kind(actor)==CombatActorKind::player)return events.EmitCanTakeAction(actor);
        if(mode==1u && name=="me_can_take_action" && actors.Kind(actor)==CombatActorKind::monster)return events.EmitMonsterCanTakeAction(actor);
        throw std::logic_error("unsupported Combat turn event");
    }
    std::uint32_t ReadWord(std::uint32_t a)override{if(a==image+832u)return manager.TurnCount(actor);
        if(actors.Kind(actor)==CombatActorKind::monster && a==image+716u+pal4::ActorManagerFacetActionEvents::kPendingOffset)return actors.Monster(actor).PendingTurnEvents();
        throw std::out_of_range("Combat turn facet word");}
    void WriteWord(std::uint32_t a,std::uint32_t value)override{if(actors.Kind(actor)==CombatActorKind::monster && a==image+716u+pal4::ActorManagerFacetActionEvents::kPendingOffset){actors.Monster(actor).SetPendingTurnEvents(value);return;}
        throw std::logic_error("unexpected Combat turn facet write");}
    void HandleStateEvent(std::uint32_t f)override{Facet(f);auto* selected=actors.Kind(actor)==CombatActorKind::player?&state:monster_state;
        if(!selected)throw std::logic_error("Monster turn state is not bound");
        selected->Begin(actor,image);
        struct End{ICombatTurnStateRuntime& state;~End(){state.End();}} end{*selected};
        (void)pal4::ActorManagerCombatEvent::Handle(f,*selected,static_cast<pal4::IActorManagerTurnAlphaRuntime&>(*selected));}
    std::uint8_t CheckState3(std::uint32_t a)override{Actor(a);return static_cast<std::uint8_t>(actors.Kind(actor)==CombatActorKind::player?
        actors.Player(actor).ActorState().current[77u]==3u:actors.Monster(actor).HealthState()==3);}
    void ProcessActorEvents(std::uint32_t a)override{
        Actor(a);
        if(!pending_monster_record)throw std::logic_error("Monster pending event processing is not bound");
        pending_monster_record(actor);
    }
    bool CombatSystemInactive()override{return system.ReadByte(system.Token()+516u)!=0u;}
    std::uint32_t ActorSlot532(std::uint32_t a)override{
        Actor(a);
        if(!player_fled)throw std::logic_error("quick Combat Player turn is not bound");
        // Original slot +532 dispatches the Player Fled lifecycle after the turn limit.
        player_fled->Fled(actor);
        return 0u;
    }
};
CombatActorTurnServices::CombatActorTurnServices(CombatActorRegistry& a,CombatSystemManagerEvents& m,
    ChapterCombatSystemOwner& s,CombatActorStartMotion& x,CombatSystemManagerAoERuntime& r,
    CombatJointEventOwner& e,ICombatTurnStateRuntime& t,ICombatTurnStateRuntime* mt,ICombatQuickEndFled* fled,
    std::function<void(std::uint32_t)> pending)
    :impl_(std::make_unique<Impl>(a,m,s,x,r,e,t,mt,fled,std::move(pending))){}
CombatActorTurnServices::~CombatActorTurnServices()=default;
float CombatActorTurnServices::Rate(std::uint32_t actor){return impl_->rates.ObjectRate(actor);}
void CombatActorTurnServices::SetProgress(std::uint32_t actor,float value){auto& p=*impl_;Impl::Scope scope(p,actor,Impl::Operation::progress);
    const auto bits=std::bit_cast<std::int32_t>(value);const auto facet=p.image+716u;
    if(p.actors.Kind(actor)==CombatActorKind::player){
        // The raw RW callback intentionally rejects all slots >= 3. Extend
        // only the typed, staged player path; 6 is still the reserve sentinel.
        const auto seat=p.ActorStateSlot20(p.image);
        if(seat>=3 && seat<6){
            p.SetProperty2(facet,bits);
            (void)p.Dispatch("re_moved_at_action_sequence",p.image,3u);
        }else (void)pal4::ActorManagerPlayerFacetActionEvents::MovedAtActionSequence(facet,bits,p);
    }
    else (void)pal4::ActorManagerFacetActionEvents::MovedAtActionSequence(facet,bits,p);
}
void CombatActorTurnServices::StartTurn(std::uint32_t actor){auto& p=*impl_;Impl::Scope scope(p,actor,Impl::Operation::start_turn);
    if(p.actors.Kind(actor)==CombatActorKind::player)
        (void)pal4::ActorManagerPlayerFacetActionEvents::CanTakeAction(p.image+716u,p);
    else {
        if(!p.monster_state)throw std::logic_error("Monster turn state is not bound");
        (void)pal4::ActorManagerFacetActionEvents::CanTakeAction(p.image+716u,p);
    }
}
}
