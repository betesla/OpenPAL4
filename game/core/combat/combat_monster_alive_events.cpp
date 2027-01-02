#include "core/combat/combat_monster_alive_events.h"
#include "core/characters/actor_manager_state_events.h"
#include "core/combat/combat_property_chain.h"
#include "core/scripting/script_property_forwarders.h"
#include <array>
#include <set>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatMonsterAliveEvents::Impl final : IActorManagerStateEventRuntime,IScriptPropertyForwardRuntime {
    static constexpr std::uint32_t actor_handle=0x1000u,root=0x2000u;
    CombatActorRegistry& registry;pal4::NativeScriptEventRouter& router;
    CombatSystemManagerEvents& manager;ICombatSchedulingContext& context;
    std::set<std::uint32_t> active;std::uint32_t current{};
    PropertyLookup properties;
    Impl(CombatActorRegistry& r,pal4::NativeScriptEventRouter& e,CombatSystemManagerEvents& m,ICombatSchedulingContext& c,PropertyLookup lookup)
        :registry(r),router(e),manager(m),context(c),properties(std::move(lookup)){if(!manager.Uses(r,e,c))throw std::invalid_argument("Combat alive owner mismatch");}
    void TouchSkillSystem(std::uint32_t actor,std::uint32_t state) override {
        if(actor!=actor_handle || state>7)throw std::invalid_argument("Combat alive skill receiver");
        context.TouchSkillSystem();
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address!=actor_handle+828u || !current)throw std::out_of_range("Combat alive state write");
        manager.SetActionState(current,value);
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==actor_handle+800u)return properties?properties(current).PropertyRoot():root;
        if(address==root+8u)return 0; // The owned initial base property has no link.
        throw std::out_of_range("Combat base property read");
    }
    std::uint32_t InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t actor) override {
        if(slot!=92 || actor!=actor_handle)throw std::invalid_argument("Combat alive property receiver");
        if(properties){
            auto& chain=properties(current);
            if(property!=chain.PropertyRoot())throw std::invalid_argument("stale Combat alive property");
            return chain.Forward92(current,std::array{chain.ActorImage()}).eax;
        }
        if(property!=root)throw std::invalid_argument("foreign Combat base property");
        return ScriptPropertyForwarders::Forward92(root,std::array{actor_handle},*this).eax;
    }
    ScriptForwardResult PreservedRegisters() override{return {};}
    ScriptForwardResult CallVirtual(std::uint32_t,std::uint32_t,std::span<const std::uint32_t>) override {
        throw std::logic_error("non-base Combat property chain is not bound");
    }
    std::uint32_t Dispatch(std::string_view event,std::span<const std::uint32_t> payload,std::uint32_t mode) override {
        if(!current || mode!=1 || payload.size()!=1 || payload[0]!=actor_handle+716u)
            throw std::invalid_argument("Combat alive event payload");
        return router.Dispatch(event,current);
    }
    void ResetObjectProperties(std::uint32_t) override{throw std::logic_error("Combat death is not bound");}
    void InvokeActorSlot(std::uint32_t,std::uint32_t) override{throw std::logic_error("Combat death is not bound");}
};
CombatMonsterAliveEvents::CombatMonsterAliveEvents(CombatActorRegistry& registry,pal4::NativeScriptEventRouter& router,
    CombatSystemManagerEvents& manager,ICombatSchedulingContext& context,PropertyLookup lookup)
    :impl_(std::make_unique<Impl>(registry,router,manager,context,std::move(lookup))){}
CombatMonsterAliveEvents::~CombatMonsterAliveEvents()=default;
ICombatSystemState& CombatMonsterAliveEvents::CanonicalState(){return impl_->context;}
void CombatMonsterAliveEvents::MirrorLevel(CombatMonsterModel& model,std::int32_t value){
    const auto actor=impl_->registry.Find(model);if(!actor)throw std::invalid_argument("foreign Combat monster");
    impl_->manager.SetLevelMirror(*actor,value);
}
void CombatMonsterAliveEvents::BecomeAlive(CombatMonsterModel& model,std::uint32_t actor){
    if(&impl_->registry.Monster(actor)!=&model || (!impl_->properties && !model.Skills().Empty()))
        throw std::logic_error("Combat monster alive owner mismatch");
    NotifyAlive(actor);
}
void CombatMonsterAliveEvents::BecomePlayerAlive(std::uint32_t actor){
    if(!impl_->properties || impl_->registry.Kind(actor)!=CombatActorKind::player)
        throw std::logic_error("Combat Player alive owner mismatch");
    NotifyAlive(actor);
}
void CombatMonsterAliveEvents::NotifyAlive(std::uint32_t actor){
    auto& p=*impl_;
    auto lease=p.registry.Retain(actor);
    if(!p.active.insert(actor).second)throw std::logic_error("Combat alive actor reentered");
    const auto previous=p.current;p.current=actor;
    struct Guard{Impl& owner;std::uint32_t actor,previous;~Guard(){owner.current=previous;owner.active.erase(actor);}} guard{p,actor,previous};
    (void)ActorManagerStateEvents::BecomeAlive(Impl::actor_handle,p);
}
}
