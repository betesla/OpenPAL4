#include "core/combat/combat_property_actor_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/characters/actor_manager_action_events.h"
#include "core/characters/actor_manager_attack_events.h"
#include <array>
#include <stdexcept>
namespace pal4::portable {
struct CombatPropertyActorEvents::Impl final:pal4::IActorManagerAttackEventRuntime,pal4::IActorManagerActionEventRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    CombatActorRegistry& registry;CombatSkillExecution& skills;ChapterCombatStatsActors& events;ICombatNormalAttackActorServices& actors;bool busy{};
    Impl(CombatActorRegistry& r,CombatSkillExecution& s,ChapterCombatStatsActors& e,ICombatNormalAttackActorServices& a):registry(r),skills(s),events(e),actors(a){}
    std::uint32_t Address(std::uint32_t id){if(!id || id>0x7ffffu || !registry.Contains(id))throw std::invalid_argument("Property event actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t a){if(a<=base || (a-base)%stride)throw std::invalid_argument("Property event actor address");const auto id=(a-base)/stride;(void)registry.Kind(id);return id;}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>base && (a-base)%stride==800u)return skills.Property(Id(a-800u)).PropertyRoot();
        if(a>base && (a-base)%stride==804u)return registry.Kind(Id(a-804u))==CombatActorKind::player?1u:2u;
        throw std::out_of_range("Property event field");
    }
    void Dispatch(std::string_view name,std::span<const std::uint32_t> words,std::uint32_t mode)override{
        if(mode!=1u || words.size()<2u || words[0]<716u)throw std::invalid_argument("Property event payload");
        const auto source=Id(words[0]-716u),target=Id(words[1]);
        if(name=="ae_use_property" && words.size()==3u)(void)events.DispatchActorDetailEvent(name,source,target,words[2]);
        else if(name=="ae_attack_missed" && words.size()==2u)(void)events.DispatchActorEvent(name,source,target);
        else throw std::invalid_argument("Property event identity");
    }
    void InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t a,std::uint32_t detail,std::uint32_t target)override{
        const auto id=Id(a);auto& chain=skills.Property(id);if(property!=chain.PropertyRoot())throw std::invalid_argument("Property property owner");
        if(slot==76u){(void)Id(target);(void)chain.Forward76(id,std::array{chain.ActorImage(),detail,target});}
        else if(slot==64u){(void)Id(detail);(void)chain.Forward64(id,std::array{chain.ActorImage(),detail});}
        else throw std::invalid_argument("Property property notification");
    }
    std::uint32_t InvokePropertySlot(std::uint32_t property,std::uint32_t slot,std::uint32_t a,std::uint32_t target)override{const auto id=Id(a);auto& chain=skills.Property(id);if(property!=chain.PropertyRoot() || slot!=48u)throw std::invalid_argument("received Property property notification");(void)Id(target);return chain.Forward48(id,std::array{chain.ActorImage(),target},Id(target)).eax;}
    std::uint32_t InvokeActorSlot144(std::uint32_t a)override{return actors.PrimaryMotionState(Id(a));}
    std::uint32_t InvokeActorSlot148(std::uint32_t a,std::uint32_t v)override{return actors.SetPrimaryMotionState(Id(a),v);}
    std::int32_t ReadMetric(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Property metric");}
    std::int64_t FloatToInteger(float)override{throw std::logic_error("unexpected Property numeric conversion");}
    std::uint32_t AddMetric8(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Property metric update");}
    void HandleEvent14(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Property lifecycle");}
    std::uint32_t Dispatch(std::string_view,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Property lifecycle");}
    void InvokeActorSlot396(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Property lifecycle");}
    struct Scope{Impl& p;CombatActorRegistry::Lease a,b;Scope(Impl& p,std::uint32_t x,std::uint32_t y):p(p),a(p.registry.Retain(x)),b(p.registry.Retain(y)){if(p.busy)throw std::logic_error("Property event reentered");p.busy=true;}~Scope(){p.busy=false;}};
};
CombatPropertyActorEvents::CombatPropertyActorEvents(CombatActorRegistry& r,CombatSkillExecution& s,ChapterCombatStatsActors& e,ICombatNormalAttackActorServices& a):impl_(std::make_unique<Impl>(r,s,e,a)){}
CombatPropertyActorEvents::~CombatPropertyActorEvents()=default;
void CombatPropertyActorEvents::Use(std::uint32_t source,std::uint32_t target,std::uint32_t record){if(!record)throw std::invalid_argument("Property record token");auto& p=*impl_;Impl::Scope scope(p,source,target);pal4::ActorManagerAttackEvents::UseProperty(p.Address(source),p.Address(target),record,p);}
void CombatPropertyActorEvents::Received(std::uint32_t target,std::uint32_t source){auto& p=*impl_;Impl::Scope scope(p,target,source);(void)pal4::ActorManagerActionEvents::ForwardSlot48(p.Address(target),p.Address(source),p);}
}
