#include "core/combat/combat_cast_magic_effect.h"
#include "core/combat/original_combat_data.h"
#include "core/objects/object_memory.h"
#include "core/combat/cast_magic_task.h"
#include "core/combat/magic_action_task.h"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
namespace pal4::portable {
namespace {
std::uint32_t Word(const OriginalCombatRecord& r,std::string_view name){const auto* value=r.Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::invalid_argument("Magic record missing integer "+std::string(name));return std::get<std::uint32_t>(*value);}
}
CombatCastMagicRecord CombatCastMagicRecord::FromOriginal(const OriginalCombatRecord& record){
    const auto* extra=record.Find("HIT_EXTRA");if(!extra || !std::holds_alternative<float>(*extra) || !std::isfinite(std::get<float>(*extra)))throw std::invalid_argument("Magic record HIT_EXTRA");
    return {Word(record,"ID"),Word(record,"FELEMENTS"),Word(record,"ATTACHED_SKILL"),Word(record,"CONSUMED_MP"),Word(record,"TARGET"),std::get<float>(*extra)};
}
struct CombatCastMagicEffect::Impl final:pal4::ICastMagicTaskRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    std::uint32_t task{0x1000u},record{0x2000u};
    ObjectMemory* embedded_memory{};
    CombatActorRegistry& actors;CombatCastMagicServices services;CombatCastMagicRecord magic{};
    CombatActorRegistry::Lease source_lease,target_lease;std::uint32_t source{},target{};float scale{};
    std::vector<std::uint32_t> candidates;std::size_t cursor{};bool active{},prepared{},busy{};
    Impl(CombatActorRegistry& a,CombatCastMagicServices s):actors(a),services(std::move(s)){
        if(!services.notify_cast || !services.change_stat || !services.formula || !services.same_stage || !services.eligible || !services.allows_magic || !services.check_dodge || !services.actor_call)throw std::invalid_argument("Magic cast requires actual actor and effect services");
    }
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>(0xfffff000u-base)/stride || !actors.Contains(id))throw std::invalid_argument("Magic cast actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t address)const{if(address<=base || (address-base)%stride)throw std::invalid_argument("Magic cast actor address");const auto id=(address-base)/stride;if(!actors.Contains(id))throw std::invalid_argument("retired Magic cast actor");return id;}
    struct Guard{Impl& p;explicit Guard(Impl& x):p(x){if(!p.active || p.busy)throw std::logic_error("Magic cast unavailable or reentered");p.busy=true;}~Guard(){p.busy=false;}};
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==task+60u)return Address(source);
        if(a==task+64u)return Address(target);
        if(a==task+68u)return record;
        if(a==record+4u)return magic.element;
        if(a==record+72u)return magic.attached_skill;
        if(a==record+76u)return magic.mp_cost;
        if(a>base && (a-base)%stride==804u)return actors.Kind(Id(a-804u))==CombatActorKind::player?1u:2u;
        throw std::out_of_range("Magic cast word");
    }
    void WriteScale(std::uint32_t a,float v)override{if(a!=task+72u || !std::isfinite(v))throw std::invalid_argument("Magic cast scale");scale=v;if(embedded_memory)embedded_memory->WriteDword(a,std::bit_cast<std::uint32_t>(v));}
    void SetActorTarget(std::uint32_t a,std::uint32_t r,std::uint32_t t)override{if(r!=record)throw std::invalid_argument("Magic cast record");services.notify_cast(Id(a),magic.id,Id(t));}
    int ChangeActorValue(std::uint32_t a,std::uint32_t field,std::int32_t delta)override{return services.change_stat(Id(a),field,delta);}
    std::uint32_t MagicMode(std::uint32_t r)override{if(r!=record)throw std::invalid_argument("Magic cast record");return magic.target_kind;}
    float DamageScale(std::uint32_t index)override{return services.formula(index);}
    std::uint32_t TargetIterator(std::uint32_t a)override{if(!candidates.empty() || cursor)throw std::logic_error("Magic cast iterator reentered");candidates=services.same_stage(Id(a));for(const auto id:candidates)(void)Address(id);return 1u;}
    bool IteratorAtEnd(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Magic cast iterator");return cursor>=candidates.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Magic cast iterator");return Address(candidates[cursor]);}
    void IteratorNext(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Magic cast iterator");++cursor;}
    int ReleaseIterator(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Magic cast iterator");candidates.clear();cursor=0;return 0;}
    bool ActorEligible(std::uint32_t a)override{return services.eligible(Id(a));}
    int ActorProperty3(std::uint32_t a)override{return services.allows_magic(Id(a))?1:0;}
    int MagicRejectsSelf(std::uint32_t r)override{const auto mode=MagicMode(r);return mode==2u || mode==4u;}
    float ReadFloat(std::uint32_t a)override{if(a!=record+84u)throw std::out_of_range("Magic cast float");return magic.hit_extra;}
    bool CheckDodge(std::uint32_t a,std::uint32_t b,float bonus)override{return services.check_dodge(Id(a-340u),Id(b-340u),bonus);}
    int CallActor(std::uint32_t a,std::uint32_t slot,std::uint32_t first,std::uint32_t second)override{
        const auto id=Id(a);
        if(slot==512u || slot==488u){first=Id(first);if(slot==488u && second==record)second=magic.id;}
        else if(slot==264u){second=Id(second);}
        else if(slot==260u){second=Id(second);}
        else if(slot==340u){first=Id(first);}
        else if(slot!=396u && slot!=136u && slot!=144u)throw std::invalid_argument("Magic cast actor virtual slot");
        return services.actor_call(id,slot,first,second);
    }
};
CombatCastMagicEffect::CombatCastMagicEffect(CombatActorRegistry& a,CombatCastMagicServices s):impl_(std::make_unique<Impl>(a,std::move(s))){}
CombatCastMagicEffect::~CombatCastMagicEffect()=default;
void CombatCastMagicEffect::Begin(CombatCastMagicRecord r,std::uint32_t source,std::uint32_t target){auto& p=*impl_;if(p.active || !r.id || r.target_kind>5u)throw std::invalid_argument("Magic cast request");auto first=p.actors.Retain(source),second=p.actors.Retain(target);p.magic=r;p.source=source;p.target=target;p.source_lease=std::move(first);p.target_lease=std::move(second);p.scale=0;p.prepared=false;p.active=true;}
void CombatCastMagicEffect::BindEmbedded(std::uint32_t task,std::uint32_t record,ObjectMemory& memory){auto& p=*impl_;if(!p.active || p.prepared || p.busy || !task || !record || task>UINT32_MAX-72u || record>UINT32_MAX-84u)throw std::invalid_argument("invalid embedded Magic binding");p.task=task;p.record=record;p.embedded_memory=&memory;}
pal4::ICastMagicTaskRuntime& CombatCastMagicEffect::EmbeddedRuntime(){auto& p=*impl_;if(!p.active)throw std::logic_error("Magic runtime unavailable");return p;}
std::uint8_t CombatCastMagicEffect::StartAction(std::uint32_t child,pal4::IMagicActionTaskRuntime& runtime,pal4::IEventSubscriptionRuntime& events){auto& p=*impl_;Impl::Guard guard(p);if(p.prepared || child>UINT32_MAX-256u || child+256u!=p.task)throw std::logic_error("Magic child binding mismatch");const auto result=pal4::MagicActionTask::Process(child,runtime,events,p);p.prepared=true;return result;}
int CombatCastMagicEffect::Prepare(){auto& p=*impl_;Impl::Guard guard(p);if(p.prepared)throw std::logic_error("Magic cast already prepared");const auto result=pal4::CastMagicTask::SetTarget(p.task,p);p.prepared=true;return result;}
void CombatCastMagicEffect::ProcessQuick(){
    auto& p=*impl_;Impl::Guard guard(p);
    if(p.prepared || !p.embedded_memory)throw std::logic_error("Quick Magic requires one bound child execution");
    p.prepared=true;
    (void)pal4::CastMagicTask::Process(p.task,p);
}
int CombatCastMagicEffect::Impact(int mode){auto& p=*impl_;Impl::Guard guard(p);if(!p.prepared)throw std::logic_error("Magic cast has not started");return pal4::CastMagicTask::HandleActor(p.task,mode,p);}
int CombatCastMagicEffect::ImpactTarget(std::uint32_t target,int mode){auto& p=*impl_;Impl::Guard guard(p);if(!p.prepared)throw std::logic_error("Magic cast has not started");auto lease=p.actors.Retain(target);p.WriteScale(p.task+72u,1.f);return pal4::CastMagicTask::HandleActorInternal(p.task,p.Address(target),mode,p);}
float CombatCastMagicEffect::Scale()const{if(!impl_->active)throw std::logic_error("Magic cast is idle");return impl_->scale;}
void CombatCastMagicEffect::Close(){auto& p=*impl_;if(p.busy || !p.candidates.empty())throw std::logic_error("Magic cast callback active");p.source_lease.Reset();p.target_lease.Reset();p.source=p.target=0;p.task=0x1000u;p.record=0x2000u;p.embedded_memory=nullptr;p.active=p.prepared=false;}
}
