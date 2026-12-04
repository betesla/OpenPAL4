#include "core/combat/combat_ai_decision.h"
#include "core/combat/combat_ai_catalog.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/objects/object_memory.h"
#include "core/combat/native_skill_numeric.h"
#include <bit>
#include <map>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
struct CombatAiDecisionOwner::Impl final:pal4::IAiActionAnimationRuntime,pal4::IAiActionTargetCatalogRuntime,pal4::IAiActorStateRuntime {
    struct Cursor{std::vector<std::uint32_t> actors;std::size_t pos{};};
    CombatActorRegistry& actors;CombatActorStateQueries& states;CombatSkillExecution& skills;
    CombatStageEntry& stage;CombatSystemManagerEvents& manager;Log log;Missing missing;
    std::vector<std::array<std::uint32_t,14>> configs;std::vector<std::array<std::uint32_t,17>> properties;
    ObjectMemory memory;std::uint32_t config_base{},property_base{},task{},actor{},next_cursor{1u};
    std::map<std::uint32_t,Cursor> cursors;CombatAiDecision decision{};
    Impl(const CombatAiCatalog& c,CombatActorRegistry& a,CombatActorStateQueries& q,CombatSkillExecution& s,
         CombatStageEntry& t,CombatSystemManagerEvents& m,Log l,Missing f)
        :actors(a),states(q),skills(s),stage(t),manager(m),log(std::move(l)),missing(std::move(f)),configs(c.Configs()),properties(c.Properties()){
        if(!log || !missing)throw std::invalid_argument("AI decision requires live logging services");
        if(!configs.empty())config_base=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(configs)));
        if(!properties.empty())property_base=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(properties)));
        task=memory.Allocate(8u);
    }
    ~Impl(){if(task)(void)memory.Free(task);if(config_base)memory.UnmapBorrowed(config_base);if(property_base)memory.UnmapBorrowed(property_base);}
    void Task(std::uint32_t t)const{if(!actor || t!=task)throw std::invalid_argument("foreign AI decision task");}
    std::uint32_t ReadWord(std::uint32_t a)override{return memory.ReadDword(a);}
    float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(ReadWord(a));}
    std::uint32_t ActorAnimationId(std::uint32_t a)override{if(a!=actor)throw std::invalid_argument("foreign AI decision actor");return skills.Property(a).QueryAiType();}
    std::uint32_t FindAnimationRecord(std::uint32_t id)override{for(std::size_t i=0;i<configs.size();++i)if(configs[i][0]==id)return config_base+static_cast<std::uint32_t>(i*56u);return 0;}
    void ReportMissingActor()override{missing(0u);}
    void BeginMissingAnimation()override{missing(0u);}
    void ReportMissingAnimation(std::uint32_t id)override{missing(id);}
    std::uint32_t PlayAnimation(std::uint32_t t)override{Task(t);decision.config=pal4::AiActionAnimation::FindRecord(t,*this);return decision.config;}
    std::uint32_t AnimationId(std::uint32_t t)override{Task(t);return pal4::AiActionAnimation::GetAnimationId(t,*this);}
    std::uint32_t ProcessTargetSelection(std::uint32_t t,std::uint32_t c)override{Task(t);decision.team=pal4::AiTeamStateClassifier::Classify(t,c,*this);return static_cast<std::uint32_t>(decision.team);}
    std::uint32_t SelectTarget(std::uint32_t t,std::uint32_t c)override{Task(t);decision.enemy=pal4::AiEnemyStateClassifier::Classify(t,c,*this);return static_cast<std::uint32_t>(decision.enemy);}
    std::uint32_t RecordBase()override{return property_base;}
    std::uint32_t RecordCount()override{return static_cast<std::uint32_t>(properties.size());}
    void ReportMissing(std::uint32_t type)override{missing(type);}
    void ReportMissingRecord()override{missing(0u);}
    std::int32_t ConvertToInt(float v)override{return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(pal4::TruncateSkillFloat(v)));}
    std::int32_t TurnCount(std::uint32_t a)override{return std::bit_cast<std::int32_t>(manager.TurnCount(a));}
    std::int32_t CurrentStat(std::uint32_t a,std::uint32_t i)override{return actors.Kind(a)==CombatActorKind::player?actors.Player(a).CurrentStat(i):actors.Monster(a).CurrentStat(i);}
    std::int32_t MaxStat(std::uint32_t a,std::uint32_t i)override{return std::bit_cast<std::int32_t>(skills.Property(a).QueryStat(i));}
    std::uint32_t CreateActorIterator(std::uint32_t a,pal4::AiActorGroup group)override{
        if(!actors.Contains(a))throw std::invalid_argument("foreign AI stage actor");
        const bool player=(actors.Kind(a)==CombatActorKind::player)!=(group==pal4::AiActorGroup::Enemy);
        const auto token=next_cursor++;cursors.emplace(token,Cursor{player?stage.PlayerStage():stage.Stage(),0u});return token;
    }
    std::uint32_t ActorCount(std::uint32_t i)override{return static_cast<std::uint32_t>(cursors.at(i).actors.size());}
    bool ActorEnd(std::uint32_t i)override{const auto& c=cursors.at(i);return c.pos>=c.actors.size();}
    std::uint32_t ActorCurrent(std::uint32_t i)override{const auto& c=cursors.at(i);return c.actors.at(c.pos);}
    void ActorNext(std::uint32_t i)override{auto& c=cursors.at(i);if(c.pos>=c.actors.size())throw std::out_of_range("AI stage iterator");++c.pos;}
    void ActorReset(std::uint32_t i)override{cursors.at(i).pos=0;}
    bool IsDead(std::uint32_t a)override{return states.SecondaryState(a)==3u;}
    void ReleaseActorIterator(std::uint32_t i)noexcept override{cursors.erase(i);}
    void LogState(std::uint32_t t,std::string_view source,std::string_view text,const pal4::AiActorStateLog& data)override{Task(t);log(actor,source,text,data);}
};
CombatAiDecisionOwner::CombatAiDecisionOwner(const CombatAiCatalog& c,CombatActorRegistry& a,CombatActorStateQueries& q,CombatSkillExecution& s,CombatStageEntry& t,CombatSystemManagerEvents& m,Log l,Missing f):impl_(std::make_unique<Impl>(c,a,q,s,t,m,std::move(l),std::move(f))){}
CombatAiDecisionOwner::~CombatAiDecisionOwner()=default;
CombatAiDecision CombatAiDecisionOwner::Choose(std::uint32_t actor){auto& p=*impl_;if(p.actor || !p.cursors.empty())throw std::logic_error("AI decision reentered");auto lease=p.actors.Retain(actor);p.actor=actor;p.memory.WriteDword(p.task+4u,actor);p.decision={};p.decision.actor=actor;p.decision.type=p.skills.Property(actor).QueryAiType();
    struct Guard{Impl& p;~Guard(){p.actor=0;p.memory.WriteDword(p.task+4u,0u);}} guard{p};
    p.decision.property=pal4::AiActionTargetCatalog::ChooseRecord(p.task,p);return p.decision;}
std::uint32_t CombatAiDecisionOwner::ReadWord(std::uint32_t address)const{return impl_->memory.ReadDword(address);}
}
