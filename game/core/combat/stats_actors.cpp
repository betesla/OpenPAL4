#include "core/combat/stats_actors.h"

#include "core/characters/actor_facet_event_record.h"
#include "core/combat/combat_script_event_handlers.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/game_stats.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_start_owner.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct ChapterCombatStatsActors::Impl {
    static constexpr std::uint32_t manager=0x70000000u, actor_base=0x80000000u, stride=0x1000u;
    struct Cursor {std::vector<std::uint32_t> actors;std::vector<CombatActorRegistry::Lease> leases;std::size_t index{};};
    struct Record {std::uint32_t actor{},target{};};
    CombatStartOwner& start;ChapterCombatSystemOwner& system;ChapterCombatGameStats& stats;
    CombatSkillExecution& skills;NativeScriptEventRouter& router;ICombatStatsMotionFields& motion;
    std::map<std::uint32_t,Cursor> cursors;
    std::map<std::uint32_t,Record> records;
    std::uint32_t next_cursor{1};bool closed{};
    CombatJointEventOwner* joint{};CombatActorActionEvents* action_events{};
    std::function<std::optional<std::uint32_t>(std::uint32_t)> protection;

    Impl(CombatStartOwner& s,ChapterCombatSystemOwner& o,ChapterCombatGameStats& g,
         CombatSkillExecution& x,NativeScriptEventRouter& r,ICombatStatsMotionFields& m)
        :start(s),system(o),stats(g),skills(x),router(r),motion(m) {
        (void)start.Roster();
        if(!stats.Address() || system.ReadWord(system.Token()+416u)!=stats.Address() ||
           system.ReadWord(system.Token()+396u)!=start.ManagerEvents().Address())
            throw std::logic_error("Combat stats actor owners do not share a System");
        static const int domain{};router.ClaimTypedPayloadOwner(this,&domain);
    }
    void Live() const {if(closed)throw std::logic_error("Combat stats actors closed");}
    std::uint32_t Address(std::uint32_t actor) const {
        (void)start.Registry().Kind(actor);
        if(!actor || actor>(std::numeric_limits<std::uint32_t>::max()-actor_base-1192u)/stride)
            throw std::overflow_error("Combat stats actor address space exhausted");
        return actor_base+actor*stride;
    }
    std::uint32_t Resolve(std::uint32_t address) const {
        if(address<actor_base || (address-actor_base)%stride)throw std::invalid_argument("foreign Combat stats actor address");
        const auto actor=(address-actor_base)/stride;
        (void)start.Registry().Kind(actor);return actor;
    }
    std::uint32_t Validate(std::uint32_t actor_address) const {
        const auto actor=Resolve(actor_address);
        (void)start.ManagerEvents().ActionState(actor);
        return actor;
    }
    std::vector<std::uint32_t> Players() const {
        std::vector<std::uint32_t> actors;
        for(const auto& entry:start.Roster().Players()) {
            if(start.Registry().Find(*entry.model)!=entry.actor)throw std::logic_error("Combat Player roster identity changed");
            actors.push_back(entry.actor);
        }
        return actors;
    }
    std::vector<std::uint32_t> Monsters() const {
        std::vector<std::uint32_t> actors;
        auto& roster=start.Roster();
        for(std::size_t i=0;i<roster.Monsters().size();++i) {
            const auto id=roster.MonsterActor(i);
            if(start.Registry().Find(*roster.Monsters()[i])!=id)throw std::logic_error("Combat Monster roster identity changed");
            actors.push_back(id);
        }
        return actors;
    }
    const Record& Event(std::uint32_t token) const {
        if(router.CurrentTypedPayloadOwner()!=this)throw std::invalid_argument("foreign Combat stats event domain");
        return records.at(token);
    }
};

ChapterCombatStatsActors::ChapterCombatStatsActors(CombatStartOwner& start,ChapterCombatSystemOwner& system,
    ChapterCombatGameStats& stats,CombatSkillExecution& skills,NativeScriptEventRouter& router,
    ICombatStatsMotionFields& motion)
    :impl_(std::make_unique<Impl>(start,system,stats,skills,router,motion)) {
    try {
        skills.BindReviveEvents(*this,start.Registry(),router);
        try {stats.BindActors(this);}
        catch(...) {skills.UnbindReviveEvents(*this);throw;}
    } catch(...) {router.ReleaseTypedPayloadOwner(impl_.get());throw;}
}
ChapterCombatStatsActors::~ChapterCombatStatsActors(){try{Close();}catch(...){std::terminate();}}
void ChapterCombatStatsActors::Close(){
    auto& p=*impl_;if(p.closed)return;
    if(!p.cursors.empty() || !p.records.empty() || p.joint || p.action_events || p.protection)throw std::logic_error("Combat stats actor dispatch, iterator or joint binding still active");
    p.stats.BindActors(nullptr);
    p.skills.UnbindReviveEvents(*this);
    p.router.ReleaseTypedPayloadOwner(&p);p.closed=true;
}
void ChapterCombatStatsActors::BindActorEvents(CombatActorActionEvents& events){auto& p=*impl_;p.Live();if(p.action_events)throw std::logic_error("Combat stats actor events already bound");p.action_events=&events;}
void ChapterCombatStatsActors::UnbindActorEvents(CombatActorActionEvents& events){auto& p=*impl_;p.Live();if(p.action_events!=&events)throw std::invalid_argument("foreign Combat stats actor events");p.action_events=nullptr;}
void ChapterCombatStatsActors::BindProtectionResolver(std::function<std::optional<std::uint32_t>(std::uint32_t)> resolver){auto& p=*impl_;p.Live();if(p.protection || !resolver)throw std::invalid_argument("Combat protection resolver binding");p.protection=std::move(resolver);}
void ChapterCombatStatsActors::UnbindProtectionResolver(){auto& p=*impl_;p.Live();p.protection={};}
void ChapterCombatStatsActors::BindJointEvents(CombatJointEventOwner& joint){auto& p=*impl_;p.Live();if(p.joint || !joint.Uses(p.system.Memory(),p.start.Registry(),p.router))throw std::invalid_argument("Combat stats joint event owner mismatch");p.joint=&joint;}
void ChapterCombatStatsActors::UnbindJointEvents(CombatJointEventOwner& joint){auto& p=*impl_;p.Live();if(p.joint!=&joint)throw std::invalid_argument("foreign Combat stats joint event owner");p.joint=nullptr;}
std::uint32_t ChapterCombatStatsActors::DispatchActorEvent(std::string_view name,std::uint32_t actor,std::optional<std::uint32_t> target){
    return DispatchActorDetailEvent(name,actor,target.value_or(0u),0u);
}
std::uint32_t ChapterCombatStatsActors::DispatchActorDetailEvent(std::string_view name,std::uint32_t actor,std::uint32_t target_id,std::uint32_t detail){
    auto& p=*impl_;p.Live();
    const std::optional<std::uint32_t> target=target_id?std::optional<std::uint32_t>{target_id}:std::nullopt;
    if(detail && name!="ae_stunt" && name!="ae_cast_magic" && name!="ae_use_property")throw std::invalid_argument("unexpected Combat event detail");
    const auto bindings=CombatScriptEventHandlers::Bindings();
    const auto binding=std::find_if(bindings.begin(),bindings.end(),[&](const auto& b){return b.name==name && b.mode==3u && b.callback!=0x5748c0u;});
    if(binding==bindings.end())
        throw std::invalid_argument("unsupported Combat stats actor event");
    const auto callback=binding->callback;
    const bool needs_target=callback==0x574600u || callback==0x574650u || callback==0x5746a0u ||
        callback==0x5746f0u || callback==0x574740u || callback==0x574790u ||
        callback==0x5747e0u || callback==0x574b40u;
    if(needs_target && !target)throw std::invalid_argument("Combat stats event requires its actual target");
    auto actor_lease=p.start.Registry().Retain(actor);
    std::optional<CombatActorRegistry::Lease> target_lease;
    if(target)target_lease.emplace(p.start.Registry().Retain(*target));
    const auto actor_address=p.Address(actor),target_address=target?p.Address(*target):0u;
    const auto token=p.system.Memory().Allocate(detail?12u:8u);
    struct Retire {Impl& p;std::uint32_t token;~Retire(){p.records.erase(token);(void)p.system.Memory().Free(token);}} retire{p,token};
    p.system.Memory().WriteDword(token,actor_address+ActorFacetEventRecord::kActorFacetOffset);
    p.system.Memory().WriteDword(token+4u,target_address);
    if(detail)p.system.Memory().WriteDword(token+8u,detail);
    p.records.emplace(token,Impl::Record{actor,target.value_or(0u)});
    return p.router.DispatchTyped(name,token,&p);
}
bool ChapterCombatStatsActors::OwnsCurrentPayload(std::uint32_t token)const noexcept{
    const auto& p=*impl_;return !p.closed && p.router.CurrentTypedPayloadOwner()==&p && p.records.contains(token);
}
std::uint32_t ChapterCombatStatsActors::DecodeActorIdentity(std::uint32_t token)const{
    auto& p=*impl_;p.Live();const auto& record=p.Event(token);
    const auto facet=p.system.Memory().ReadDword(token);
    if(facet!=p.Address(record.actor)+ActorFacetEventRecord::kActorFacetOffset)
        throw std::logic_error("Combat stats event facet changed during dispatch");
    return record.actor;
}
std::uint32_t ChapterCombatStatsActors::Actor(std::uint32_t token)const{return DecodeActorIdentity(token);}
std::uint32_t ChapterCombatStatsActors::Target(std::uint32_t token)const{
    auto& p=*impl_;p.Live();const auto& record=p.Event(token);
    if(!record.target || p.system.Memory().ReadDword(token+4u)!=p.Address(record.target))
        throw std::logic_error("Combat stats event target missing or changed during dispatch");
    return record.target;
}
std::uint32_t ChapterCombatStatsActors::ActorFromFacet(std::uint32_t token){
    auto& p=*impl_;p.Live();
    if(p.joint && p.joint->OwnsActor(token)){
        const auto actor=p.joint->DecodeActor(token),facet=p.system.Memory().ReadDword(token);
        if(facet!=p.Address(actor)+ActorFacetEventRecord::kActorFacetOffset)throw std::logic_error("Combat joint event facet changed during dispatch");
        return ActorFacetEventRecord::ActorFromFacetValue(facet);
    }
    if(p.action_events && p.action_events->OwnsCurrentPayload(token))return p.Address(p.action_events->Actor(token));
    if(p.protection && !p.router.CurrentTypedPayloadOwner()){
        if(const auto actor=p.protection(token))return p.Address(*actor);
    }
    const auto& record=p.Event(token);
    const auto facet=p.system.Memory().ReadDword(token);
    if(facet!=p.Address(record.actor)+ActorFacetEventRecord::kActorFacetOffset)
        throw std::logic_error("Combat stats event facet changed during dispatch");
    return ActorFacetEventRecord::ActorFromFacetValue(facet);
}
std::uint32_t ChapterCombatStatsActors::ReadWord(std::uint32_t address){
    auto& p=*impl_;p.Live();
    if(address>=4u){
        const auto it=p.records.find(address-4u);
        if(it!=p.records.end()){
            const auto& record=p.Event(it->first);
            if(!record.target)throw std::logic_error("Combat stats event has no target");
            const auto value=p.system.Memory().ReadDword(address);
            if(value!=p.Address(record.target))throw std::logic_error("Combat stats event target changed during dispatch");
            return value;
        }
    }
    if(address>=804u){
        const auto base=address-804u;
        if(base>=Impl::actor_base && (base-Impl::actor_base)%Impl::stride==0u){
            const auto actor=p.Validate(base);return p.start.Registry().Kind(actor)==CombatActorKind::player?1u:2u;
        }
    }
    if(address>=1192u){
        const auto base=address-1192u;
        if(base>=Impl::actor_base && (base-Impl::actor_base)%Impl::stride==0u)
            return p.start.Registry().Player(p.Validate(base)).RoleData().words[4];
    }
    throw std::out_of_range("foreign Combat stats word");
}
void ChapterCombatStatsActors::WriteWord(std::uint32_t,std::uint32_t){throw std::logic_error("Combat stats actor provider is read only");}
std::uint32_t ChapterCombatStatsActors::UpdateStat(std::uint32_t owner,std::uint32_t stat,std::uint32_t value){
    auto& p=*impl_;p.Live();if(owner!=p.stats.Address())throw std::invalid_argument("foreign Combat stats owner");return p.stats.UpdateStat(stat,value);
}
std::uint32_t ChapterCombatStatsActors::GetActorManager(){impl_->Live();return Impl::manager;}
std::uint32_t ChapterCombatStatsActors::CreateIterator(std::uint32_t collection){
    auto& p=*impl_;p.Live();if(collection!=Impl::manager+32u || !p.next_cursor)throw std::invalid_argument("foreign Combat Player collection");
    Impl::Cursor cursor;cursor.actors=p.Players();cursor.leases.reserve(cursor.actors.size());
    for(auto actor:cursor.actors)cursor.leases.push_back(p.start.Registry().Retain(actor));
    const auto id=p.next_cursor++;p.cursors.emplace(id,std::move(cursor));return id;
}
std::uint32_t ChapterCombatStatsActors::IteratorDone(std::uint32_t id){auto& c=impl_->cursors.at(id);return c.index==c.actors.size();}
std::uint32_t ChapterCombatStatsActors::IteratorCurrent(std::uint32_t id){auto& c=impl_->cursors.at(id);return impl_->Address(c.actors.at(c.index));}
void ChapterCombatStatsActors::IteratorAdvance(std::uint32_t id){auto& c=impl_->cursors.at(id);if(c.index>=c.actors.size())throw std::out_of_range("Combat stats iterator end");++c.index;}
std::uint32_t ChapterCombatStatsActors::DestroyIterator(std::uint32_t id,std::uint32_t flag){if(flag!=1u || impl_->cursors.erase(id)!=1u)throw std::invalid_argument("foreign Combat stats iterator");return 0u;}
std::uint32_t ChapterCombatStatsActors::MonsterState(std::uint32_t address){auto& p=*impl_;return p.motion.SecondaryMotionState(p.Validate(address));}
std::uint32_t ChapterCombatStatsActors::ActorProperty52(std::uint32_t address,std::uint32_t index){
    auto& p=*impl_;return p.skills.Property(p.Validate(address)).QueryCurrentStat(index);
}
std::uint32_t ChapterCombatStatsActors::ActorProperty48(std::uint32_t address,std::uint32_t index){
    auto& p=*impl_;return p.skills.Property(p.Validate(address)).QueryStat(index);
}
std::uint32_t ChapterCombatStatsActors::ActorMetric252(std::uint32_t address){auto& p=*impl_;return p.motion.Metric832(p.Validate(address));}
std::int32_t ChapterCombatStatsActors::AverageProperty4(std::uint32_t collection){
    auto& p=*impl_;p.Live();
    if(collection!=Impl::manager && collection!=Impl::manager+32u)throw std::invalid_argument("foreign Combat average collection");
    const auto actors=collection==Impl::manager?p.Monsters():p.Players();
    if(actors.empty())throw std::domain_error("original Combat average divides by zero");
    std::uint32_t sum{};for(auto actor:actors)sum+=ActorProperty52(p.Address(actor),4u);
    return std::bit_cast<std::int32_t>(sum/static_cast<std::uint32_t>(actors.size()));
}
} // namespace pal4::portable
