#include "core/combat/combat_stunt_effect.h"
#include "core/combat/original_combat_data.h"
#include "core/combat/stunt_task.h"
#include "core/combat/stunt_action_task.h"
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
namespace pal4::portable {
namespace {
std::uint32_t Word(const OriginalCombatRecord& r,std::string_view name){const auto* value=r.Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::invalid_argument("Stunt record missing integer "+std::string(name));return std::get<std::uint32_t>(*value);}
}
CombatStuntEffectRecord CombatStuntEffectRecord::FromOriginal(const OriginalCombatRecord& r){
    CombatStuntEffectRecord result{Word(r,"ID"),Word(r,"ATTACHED_SKILL"),Word(r,"CONSUMED_RAGE"),Word(r,"CONSUMED_MONEY"),Word(r,"TARGET"),{}, {}};
    for(unsigned i=0;i<5;++i){const auto name="SCP_ID_"+std::to_string(i+1u);result.item_ids[i]=Word(r,name);result.item_counts[i]=Word(r,name+"_NUMBER");}
    return result;
}
struct CombatStuntEffect::Impl final:pal4::IStuntTaskRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    std::uint32_t task=0x1000u,record=0x2000u;
    CombatActorRegistry& actors;CombatStuntEffectServices services;CombatStuntEffectRecord stunt{};
    CombatActorRegistry::Lease source_lease,target_lease;std::uint32_t source{},target{};float scale{};
    std::vector<std::uint32_t> candidates;std::size_t cursor{};bool active{},prepared{},busy{};
    Impl(CombatActorRegistry& a,CombatStuntEffectServices s):actors(a),services(std::move(s)){
        if(!services.notify_stunt || !services.change_stat || !services.change_money || !services.change_item || !services.group_scale || !services.same_stage || !services.eligible || !services.allows_action || !services.ready || !services.notify_hit || !services.trigger_skill || !services.set_state12 || !services.set_state_one)throw std::invalid_argument("Stunt requires actual actor and effect services");
    }
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>(0xfffff000u-base)/stride || !actors.Contains(id))throw std::invalid_argument("Stunt actor");return base+id*stride;}
    std::uint32_t Id(std::uint32_t a)const{if(a<=base || (a-base)%stride)throw std::invalid_argument("Stunt actor address");const auto id=(a-base)/stride;if(!actors.Contains(id))throw std::invalid_argument("retired Stunt actor");return id;}
    struct Guard{Impl& p;explicit Guard(Impl& x):p(x){if(!p.active || p.busy)throw std::logic_error("Stunt unavailable or reentered");p.busy=true;}~Guard(){p.busy=false;}};
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==task+60u)return Address(source);
        if(a==task+64u)return Address(target);
        if(a==task+68u)return record;
        if(a==record+112u)return stunt.attached_skill;
        if(a==record+116u)return stunt.rage_cost;
        if(a==record+120u)return stunt.money_cost;
        if(a>=record+72u && a<record+92u && (a-record-72u)%4u==0u)return stunt.item_ids[(a-record-72u)/4u];
        if(a>=record+92u && a<record+112u && (a-record-92u)%4u==0u)return stunt.item_counts[(a-record-92u)/4u];
        throw std::out_of_range("Stunt word");
    }
    void WriteFloat(std::uint32_t a,float v)override{if(a!=task+72u || !std::isfinite(v))throw std::invalid_argument("Stunt scale");scale=v;}
    void SetStuntTarget(std::uint32_t a,std::uint32_t r,std::uint32_t t)override{if(r!=record)throw std::invalid_argument("Stunt record");services.notify_stunt(Id(a),stunt.id,Id(t));}
    void AdjustStuntCost(std::uint32_t a,std::uint32_t field,std::int32_t delta)override{services.change_stat(Id(a),field,delta);}
    void AdjustActorValue(std::uint32_t a,std::int32_t delta)override{services.change_money(Id(a),delta);}
    std::uint32_t ApplyActorEffect(std::uint32_t a,std::uint32_t id,std::int32_t delta)override{return services.change_item(Id(a),id,delta);}
    std::uint32_t StuntTargetKind(std::uint32_t r)override{if(r!=record)throw std::invalid_argument("Stunt record");return stunt.target_kind;}
    std::uint32_t GameDatabase()override{throw std::logic_error("Stunt uses live formula provider");}
    float FloatArrayElement(std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt uses live formula provider");}
    float GroupDamageScale()override{return services.group_scale();}
    std::uint32_t TargetIterator(std::uint32_t a)override{if(!candidates.empty() || cursor)throw std::logic_error("Stunt iterator reentered");candidates=services.same_stage(Id(a));for(const auto id:candidates)(void)Address(id);return 1u;}
    bool IteratorAtEnd(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Stunt iterator");return cursor>=candidates.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Stunt iterator");return Address(candidates[cursor]);}
    void IteratorNext(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Stunt iterator");++cursor;}
    std::uint32_t DestroyIterator(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Stunt iterator");candidates.clear();cursor=0;return 0;}
    bool CandidateEligible(std::uint32_t a)override{return services.eligible(Id(a));}
    std::uint32_t ActorProperty(std::uint32_t a,std::uint32_t mode)override{return services.allows_action(Id(a),mode)?1u:0u;}
    std::uint32_t ActorReady(std::uint32_t a)override{return services.ready(Id(a))?1u:0u;}
    std::uint32_t StuntIncludesSelf(std::uint32_t r)override{const auto kind=StuntTargetKind(r);return kind==2u || kind==4u;}
    void ApplyTargetHit(std::uint32_t t,std::uint32_t a,std::uint32_t r)override{if(r!=record)throw std::invalid_argument("Stunt hit record");services.notify_hit(Id(t),Id(a),stunt.id);}
    void NotifySource(std::uint32_t a,std::uint32_t skill,std::uint32_t t)override{services.trigger_skill(Id(a),skill,Id(t));}
    std::uint32_t SetTargetState12(std::uint32_t t,std::uint32_t a)override{return services.set_state12(Id(t),Id(a));}
    std::uint32_t SetTargetStateOne(std::uint32_t t)override{return services.set_state_one(Id(t));}
};
CombatStuntEffect::CombatStuntEffect(CombatActorRegistry& a,CombatStuntEffectServices s):impl_(std::make_unique<Impl>(a,std::move(s))){}
CombatStuntEffect::~CombatStuntEffect()=default;
void CombatStuntEffect::Begin(CombatStuntEffectRecord r,std::uint32_t source,std::uint32_t target){auto& p=*impl_;if(p.active || !r.id || r.target_kind>5u)throw std::invalid_argument("Stunt request");auto first=p.actors.Retain(source),second=p.actors.Retain(target);p.stunt=r;p.source=source;p.target=target;p.source_lease=std::move(first);p.target_lease=std::move(second);p.scale=0;p.prepared=false;p.active=true;}
void CombatStuntEffect::BindEmbedded(std::uint32_t task,std::uint32_t record){auto& p=*impl_;if(!p.active || p.prepared || p.busy || !task || !record || task>UINT32_MAX-72u || record>UINT32_MAX-120u)throw std::invalid_argument("invalid embedded Stunt binding");p.task=task;p.record=record;}
pal4::IStuntTaskRuntime& CombatStuntEffect::EmbeddedRuntime(){auto& p=*impl_;if(!p.active)throw std::logic_error("Stunt runtime unavailable");return p;}
std::uint8_t CombatStuntEffect::StartAction(std::uint32_t child,pal4::IStuntActionTaskRuntime& runtime,pal4::IEventSubscriptionRuntime& events){auto& p=*impl_;Impl::Guard guard(p);if(p.prepared || child>UINT32_MAX-256u || child+256u!=p.task)throw std::logic_error("Stunt child binding mismatch");const auto result=pal4::StuntActionTask::Process(child,runtime,events,p);p.prepared=true;return result;}
std::uint32_t CombatStuntEffect::Prepare(){auto& p=*impl_;Impl::Guard guard(p);if(p.prepared)throw std::logic_error("Stunt already prepared");const auto result=pal4::StuntTask::SetTarget(p.task,p);p.prepared=true;return result;}
std::uint8_t CombatStuntEffect::Impact(){auto& p=*impl_;Impl::Guard guard(p);if(!p.prepared)throw std::logic_error("Stunt has not started");return pal4::StuntTask::HandleActor(p.task,p);}
std::uint8_t CombatStuntEffect::ImpactTarget(std::uint32_t target){auto& p=*impl_;Impl::Guard guard(p);if(!p.prepared)throw std::logic_error("Stunt has not started");auto lease=p.actors.Retain(target);p.scale=1.f;return pal4::StuntTask::HandleActorInternal(p.task,p.Address(target),p);}
float CombatStuntEffect::Scale()const{if(!impl_->active)throw std::logic_error("Stunt is idle");return impl_->scale;}
void CombatStuntEffect::Close(){auto& p=*impl_;if(p.busy || !p.candidates.empty())throw std::logic_error("Stunt callback active");p.source_lease.Reset();p.target_lease.Reset();p.source=p.target=0;p.task=0x1000u;p.record=0x2000u;p.active=p.prepared=false;}
}
