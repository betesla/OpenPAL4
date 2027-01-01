#include "core/combat/combat_magic_actor_events.h"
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
struct CombatMagicActorEvents::Impl final:pal4::IActorManagerAttackEventRuntime,pal4::IActorManagerActionEventRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    CombatActorRegistry& registry;CombatSkillExecution& skills;ChapterCombatStatsActors& events;ICombatNormalAttackActorServices& actors;bool busy{};
    Impl(CombatActorRegistry& r,CombatSkillExecution& s,ChapterCombatStatsActors& e,ICombatNormalAttackActorServices& a):registry(r),skills(s),events(e),actors(a){}
    std::uint32_t Address(std::uint32_t id){if(!id || id>0x7ffffu || !registry.Contains(id))throw std::invalid_argument("Magic event actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t a){if(a<=base || (a-base)%stride)throw std::invalid_argument("Magic event actor address");const auto id=(a-base)/stride;(void)registry.Kind(id);return id;}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>base && (a-base)%stride==800u)return skills.Property(Id(a-800u)).PropertyRoot();
        if(a>base && (a-base)%stride==804u)return registry.Kind(Id(a-804u))==CombatActorKind::player?1u:2u;
        throw std::out_of_range("Magic event field");
    }
    void Dispatch(std::string_view name,std::span<const std::uint32_t> words,std::uint32_t mode)override{
        if(mode!=1u || words.size()<2u || words[0]<716u)throw std::invalid_argument("Magic event payload");
        const auto source=Id(words[0]-716u),target=Id(words[1]);
        if(name=="ae_cast_magic" && words.size()==3u)(void)events.DispatchActorDetailEvent(name,source,target,words[2]);
        else if(name=="ae_attack_missed" && words.size()==2u)(void)events.DispatchActorEvent(name,source,target);
        else throw std::invalid_argument("Magic event identity");
    }
    void InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t a,std::uint32_t detail,std::uint32_t target)override{
        const auto id=Id(a);auto& chain=skills.Property(id);if(property!=chain.PropertyRoot())throw std::invalid_argument("Magic property owner");
        if(slot==68u){(void)Id(target);(void)chain.Forward68(id,std::array{chain.ActorImage(),detail,target});}
        else if(slot==64u){(void)Id(detail);(void)chain.Forward64(id,std::array{chain.ActorImage(),detail});}
        else throw std::invalid_argument("Magic property notification");
    }
    std::uint32_t InvokePropertySlot(std::uint32_t property,std::uint32_t slot,std::uint32_t a,std::uint32_t target)override{const auto id=Id(a);auto& chain=skills.Property(id);if(property!=chain.PropertyRoot() || slot!=40u)throw std::invalid_argument("received Magic property notification");(void)Id(target);return chain.Forward40(id,std::array{chain.ActorImage(),target},[&]{skills.NotifyImmunityNormal(id);},Id(target)).eax;}
    std::uint32_t InvokeActorSlot144(std::uint32_t a)override{return actors.PrimaryMotionState(Id(a));}
    std::uint32_t InvokeActorSlot148(std::uint32_t a,std::uint32_t v)override{return actors.SetPrimaryMotionState(Id(a),v);}
    std::int32_t ReadMetric(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Magic metric");}
    std::int64_t FloatToInteger(float)override{throw std::logic_error("unexpected Magic numeric conversion");}
    std::uint32_t AddMetric8(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Magic metric update");}
    void HandleEvent14(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Magic lifecycle");}
    std::uint32_t Dispatch(std::string_view,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Magic lifecycle");}
    void InvokeActorSlot396(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Magic lifecycle");}
    struct Scope{Impl& p;CombatActorRegistry::Lease a,b;Scope(Impl& p,std::uint32_t x,std::uint32_t y):p(p),a(p.registry.Retain(x)),b(p.registry.Retain(y)){if(p.busy)throw std::logic_error("Magic event reentered");p.busy=true;}~Scope(){p.busy=false;}};
};
CombatMagicActorEvents::CombatMagicActorEvents(CombatActorRegistry& r,CombatSkillExecution& s,ChapterCombatStatsActors& e,ICombatNormalAttackActorServices& a):impl_(std::make_unique<Impl>(r,s,e,a)){}
CombatMagicActorEvents::~CombatMagicActorEvents()=default;
void CombatMagicActorEvents::Cast(std::uint32_t source,std::uint32_t target,std::uint32_t record){if(!record)throw std::invalid_argument("Magic record token");auto& p=*impl_;Impl::Scope scope(p,source,target);pal4::ActorManagerAttackEvents::CastMagic(p.Address(source),p.Address(target),record,p);}
void CombatMagicActorEvents::Received(std::uint32_t target,std::uint32_t source){auto& p=*impl_;Impl::Scope scope(p,target,source);(void)pal4::ActorManagerActionEvents::ForwardSlot40(p.Address(target),p.Address(source),p);}
void CombatMagicActorEvents::Missed(std::uint32_t source,std::uint32_t target){auto& p=*impl_;Impl::Scope scope(p,source,target);pal4::ActorManagerAttackEvents::AttackMissed(p.Address(source),p.Address(target),p);}
}
