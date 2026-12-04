#include "core/combat/combat_stunt_impact_consumer.h"

#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/stunt_task.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kActorBase = 0x20000000u;
constexpr std::uint32_t kActorStride = 0x1000u;
constexpr std::uint32_t kTaskAddress = 0x70000000u;
constexpr std::uint32_t kRecordAddress = 0x71000000u;
std::uint32_t ActorAddress(std::uint32_t id) {
    if (!id || id > (std::numeric_limits<std::uint32_t>::max()-kActorBase)/kActorStride)
        throw std::overflow_error("Combat Stunt actor address exhausted");
    return kActorBase+id*kActorStride;
}
std::string_view EventName(std::span<const std::byte> event) {
    constexpr std::size_t offset=128,capacity=64;
    if(event.size()<offset+capacity)throw std::invalid_argument("truncated Combat Stunt AMF event");
    const auto* begin=reinterpret_cast<const char*>(event.data()+offset);
    const auto* end=std::find(begin,begin+capacity,'\0');
    if(end==begin+capacity)throw std::invalid_argument("unterminated Combat Stunt AMF name");
    return {begin,static_cast<std::size_t>(end-begin)};
}
}

class CombatStuntImpactConsumer::Impl final {
    struct Action {
        CombatStuntImpactRecord record;
        std::uint32_t source{},target{},source_address{},target_address{};
        std::string animation;
        ActorPlayback* playback{};
        CombatActorRegistry::Lease source_lease,target_lease;
        std::size_t impacts{};
        bool busy{},callback_bound{};
        std::vector<std::uint32_t> candidates;
        std::size_t cursor{};
    };
    CombatActorRegistry& registry;
    CombatSkillExecution& skills;
    PlaybackResolver playback_resolver;
    CombatStuntImpactServices services;
    std::map<std::uint32_t,Action> actions;
    bool closed{};

    Action& Require(std::uint32_t source) {
        const auto it=actions.find(source);
        if(closed || it==actions.end())throw std::out_of_range("Combat Stunt action is not active");
        return it->second;
    }
    bool IsActor(std::uint32_t address) const noexcept {
        if(address<kActorBase)return false;
        const auto relative=address-kActorBase;
        const auto id=relative/kActorStride;
        return relative%kActorStride==0 && registry.Contains(id);
    }
    std::uint32_t ActorId(std::uint32_t address) const {
        if(!IsActor(address))throw std::invalid_argument("foreign Combat Stunt actor address");
        return (address-kActorBase)/kActorStride;
    }
    Action& ForTask(std::uint32_t task) {
        if(task!=kTaskAddress)throw std::invalid_argument("foreign Combat Stunt task address");
        for(auto& [id,action]:actions){(void)id;if(action.busy)return action;}
        throw std::logic_error("Combat Stunt task has no active owner");
    }
    void Impact(Action& action,std::uint32_t candidate) {
        if(action.busy || action.impacts)throw std::logic_error("Combat Stunt AMF impact fired twice or reentered");
        action.busy=true;
        struct Reset{bool& value;~Reset(){value=false;}} reset{action.busy};
        class Runtime final:public IStuntTaskRuntime {
            Impl& owner;Action& action;
            std::uint32_t Actor(std::uint32_t a) const{return owner.ActorId(a);}
        public:
            Runtime(Impl& p,Action& a):owner(p),action(a){}
            std::uint32_t ReadWord(std::uint32_t a)override{
                if(a==kTaskAddress+60u)return action.source_address;
                if(a==kTaskAddress+64u)return action.target_address;
                if(a==kTaskAddress+68u)return kRecordAddress;
                if(a==kRecordAddress)return action.record.id;
                if(a==kRecordAddress+112u)return action.record.attached_skill;
                if(a==kRecordAddress+136u)return action.record.target_kind;
                throw std::out_of_range("Combat Stunt impact word");
            }
            void WriteFloat(std::uint32_t a,float v)override{
                if(a!=kTaskAddress+72u || !std::isfinite(v))throw std::invalid_argument("Combat Stunt impact scale");
            }
            void SetStuntTarget(std::uint32_t,std::uint32_t,std::uint32_t)override{}
            void AdjustStuntCost(std::uint32_t,std::uint32_t,std::int32_t)override{throw std::logic_error("Stunt cost belongs to action start");}
            void AdjustActorValue(std::uint32_t,std::int32_t)override{throw std::logic_error("Stunt money cost belongs to action start");}
            std::uint32_t ApplyActorEffect(std::uint32_t,std::uint32_t,std::int32_t)override{throw std::logic_error("Stunt GOM effect provider is not bound");}
            std::uint32_t StuntTargetKind(std::uint32_t a)override{if(a!=kRecordAddress)throw std::invalid_argument("foreign Stunt record");return action.record.target_kind;}
            std::uint32_t GameDatabase()override{throw std::logic_error("portable Stunt impact does not use a legacy database image");}
            float FloatArrayElement(std::uint32_t,std::uint32_t)override{throw std::logic_error("portable Stunt impact uses owned group scale");}
            float GroupDamageScale()override{return owner.services.group_damage_scale();}
            std::uint32_t TargetIterator(std::uint32_t a)override{
                if(a!=action.target_address)throw std::invalid_argument("Stunt target iterator identity");
                action.candidates=owner.services.stage_order(Actor(a));action.cursor=0;
                for(const auto id:action.candidates)if(!owner.registry.Contains(id))throw std::invalid_argument("Stunt stage iterator returned an unregistered actor");
                if(std::set<std::uint32_t>(action.candidates.begin(),action.candidates.end()).size()!=action.candidates.size())
                    throw std::invalid_argument("Stunt stage iterator returned duplicate actors");
                return 1u;
            }
            bool IteratorAtEnd(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Stunt iterator token");return action.cursor>=action.candidates.size();}
            std::uint32_t IteratorCurrent(std::uint32_t i)override{if(i!=1u || action.cursor>=action.candidates.size())throw std::out_of_range("Stunt iterator current");return ActorAddress(action.candidates[action.cursor]);}
            void IteratorNext(std::uint32_t i)override{if(i!=1u || action.cursor>=action.candidates.size())throw std::out_of_range("Stunt iterator advance");++action.cursor;}
            std::uint32_t DestroyIterator(std::uint32_t i)override{if(i!=1u)throw std::invalid_argument("Stunt iterator token");action.candidates.clear();action.cursor=0;return 0u;}
            bool CandidateEligible(std::uint32_t a)override{return owner.services.actor_ready(Actor(a));}
            std::uint32_t ActorProperty(std::uint32_t a,std::uint32_t mode)override{return owner.services.actor_property(Actor(a),mode)?1u:0u;}
            std::uint32_t ActorReady(std::uint32_t a)override{return owner.services.actor_ready(Actor(a))?1u:0u;}
            std::uint32_t StuntIncludesSelf(std::uint32_t a)override{const auto kind=StuntTargetKind(a);return kind==2u || kind==4u;}
            void ApplyTargetHit(std::uint32_t t,std::uint32_t s,std::uint32_t stunt)override{
                if(stunt!=kRecordAddress)throw std::invalid_argument("Stunt hit record identity");
                owner.services.apply_hit(Actor(t),Actor(s),action.record.id);
            }
            void NotifySource(std::uint32_t s,std::uint32_t skill,std::uint32_t t)override{
                if(skill!=action.record.attached_skill)throw std::logic_error("Stunt attached-skill identity");
                owner.skills.ProcessSkill(static_cast<std::int32_t>(skill),Actor(s),Actor(s),Actor(t));
                ++action.impacts;
            }
            std::uint32_t SetTargetState12(std::uint32_t t,std::uint32_t s)override{owner.services.set_state12(Actor(t),Actor(s));return 0u;}
            std::uint32_t SetTargetStateOne(std::uint32_t t)override{owner.services.set_state_one(Actor(t));return 0u;}
        } runtime(*this,action);
        if(action.record.target_kind==3u || action.record.target_kind==4u)
            (void)StuntTask::HandleActor(kTaskAddress,runtime);
        else
            (void)StuntTask::HandleActorInternal(kTaskAddress,candidate,runtime);
    }
    void Message(std::uint32_t source,std::span<const std::byte> event) {
        auto& action=Require(source);
        if(action.busy)throw std::logic_error("Combat Stunt AMF callback reentered");
        auto name=EventName(event);std::string normalized(name);
        std::transform(normalized.begin(),normalized.end(),normalized.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(normalized.size()>2u && normalized.compare(0u,3u,"atk")==0)Impact(action,action.target_address);
        else if(normalized=="endact"){}
    }
public:
    Impl(CombatActorRegistry& actors,CombatSkillExecution& execution,
         PlaybackResolver resolve,CombatStuntImpactServices provided)
        :registry(actors),skills(execution),playback_resolver(std::move(resolve)),services(std::move(provided)) {
        if(!playback_resolver || !services.stage_order || !services.actor_property ||
           !services.actor_ready || !services.apply_hit || !services.set_state12 ||
           !services.set_state_one || !services.group_damage_scale)
            throw std::invalid_argument("Combat Stunt impact services are incomplete");
    }
    void Begin(CombatStuntImpactRecord record,std::uint32_t source,std::uint32_t target,std::string animation) {
        if(closed || actions.contains(source) || !registry.Contains(source) || !registry.Contains(target) ||
           !record.id || !record.attached_skill || !record.target_kind || animation.empty())
            throw std::invalid_argument("invalid Combat Stunt action request");
        auto& playback=playback_resolver(source);
        std::string_view expected_model;
        if(registry.Kind(source)==CombatActorKind::player)expected_model=registry.Player(source).RequestedModel();
        else {
            const auto* model=registry.Monster(source).BaseProperties().Find("MA_MODEL");
            if(!model || !std::holds_alternative<std::string>(*model))throw std::logic_error("Combat Stunt source model is absent");
            expected_model=std::get<std::string>(*model);
        }
        if(playback.ModelName()!=expected_model)throw std::invalid_argument("Combat Stunt playback belongs to another actor model");
        auto source_lease=registry.Retain(source),target_lease=registry.Retain(target);
        Action action;
        action.record=record;action.source=source;action.target=target;
        action.source_address=ActorAddress(source);action.target_address=ActorAddress(target);
        action.animation=std::move(animation);action.playback=&playback;
        action.source_lease=std::move(source_lease);action.target_lease=std::move(target_lease);
        auto [it,inserted]=actions.emplace(source,std::move(action));
        if(!inserted)throw std::logic_error("Combat Stunt source already active");
        try {
            playback.BindMessageCallback([this,source](std::span<const std::byte> event){Message(source,event);});
            it->second.callback_bound=true;
            if(!playback.SelectCaseInsensitive(it->second.animation))throw std::logic_error("Combat Stunt animation is absent from model");
        } catch(...) {
            if(it->second.callback_bound)try{it->second.playback->UnbindMessageCallback();}catch(...){}
            actions.erase(it);throw;
        }
    }
    void Retire(std::uint32_t source) {
        auto& action=Require(source);if(action.busy || !action.playback->Completed())throw std::logic_error("Combat Stunt playback has not finished");
        action.playback->UnbindMessageCallback();action.callback_bound=false;actions.erase(source);
    }
    void Cancel(std::uint32_t source) {
        auto& action=Require(source);if(action.busy)throw std::logic_error("cannot cancel Stunt during AMF dispatch");
        action.playback->UnbindMessageCallback();action.callback_bound=false;actions.erase(source);
    }
    bool Active(std::uint32_t source)const noexcept{return actions.contains(source);}
    bool PlaybackFinished(std::uint32_t source)const{return actions.at(source).playback->Completed();}
    std::size_t ImpactCount(std::uint32_t source)const{return actions.at(source).impacts;}
    void Close(){if(closed)return;if(!actions.empty())throw std::logic_error("Combat Stunt actions remain active");closed=true;}
    void Abandon() noexcept {
        for(auto& [source,action]:actions){(void)source;if(action.busy)std::terminate();
            if(action.callback_bound){try{action.playback->UnbindMessageCallback();}catch(...){std::terminate();}}}
        actions.clear();closed=true;
    }
};

CombatStuntImpactConsumer::CombatStuntImpactConsumer(CombatActorRegistry& r,CombatSkillExecution& s,
    PlaybackResolver p,CombatStuntImpactServices services):impl_(std::make_unique<Impl>(r,s,std::move(p),std::move(services))){}
CombatStuntImpactConsumer::~CombatStuntImpactConsumer(){if(impl_)impl_->Abandon();}
void CombatStuntImpactConsumer::Begin(CombatStuntImpactRecord r,std::uint32_t s,std::uint32_t t,std::string a){impl_->Begin(r,s,t,std::move(a));}
void CombatStuntImpactConsumer::Retire(std::uint32_t s){impl_->Retire(s);}
void CombatStuntImpactConsumer::Cancel(std::uint32_t s){impl_->Cancel(s);}
bool CombatStuntImpactConsumer::Active(std::uint32_t s)const noexcept{return impl_->Active(s);}
bool CombatStuntImpactConsumer::PlaybackFinished(std::uint32_t s)const{return impl_->PlaybackFinished(s);}
std::size_t CombatStuntImpactConsumer::ImpactCount(std::uint32_t s)const{return impl_->ImpactCount(s);}
void CombatStuntImpactConsumer::Close(){impl_->Close();}
}
