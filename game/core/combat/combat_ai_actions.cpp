#include "core/combat/combat_ai_actions.h"
#include "core/combat/stunt_rules.h"
#include "core/combat/magic_rules.h"
#include "core/characters/ai_action_task.h"
#include "core/combat/native_skill_numeric.h"
#include "core/base/random_number_generator.h"
#include "core/combat/combat_ai_decision.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/original_combat_data.h"
#include "core/inventory/inventory.h"
#include <algorithm>
#include <array>
#include <bit>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
constexpr std::string_view SkillRecordField(pal4::AiPipelineKind kind,std::uint32_t offset){
    if(offset==0u)return "ID";
    if(kind==pal4::AiPipelineKind::Magic){
        if(offset==8u)return "AI_CMD_TYPE";
        if(offset==80u)return "TARGET";
    }else if(kind==pal4::AiPipelineKind::Stunt){
        if(offset==4u)return "AI_CMD_TYPE";
        if(offset==136u)return "TARGET";
    }
    return {};
}
static_assert(SkillRecordField(pal4::AiPipelineKind::Stunt,0u)=="ID");
static_assert(SkillRecordField(pal4::AiPipelineKind::Stunt,4u)=="AI_CMD_TYPE");
static_assert(SkillRecordField(pal4::AiPipelineKind::Stunt,136u)=="TARGET");
static_assert(SkillRecordField(pal4::AiPipelineKind::Magic,8u)=="AI_CMD_TYPE");
static_assert(SkillRecordField(pal4::AiPipelineKind::Magic,80u)=="TARGET");
static_assert(SkillRecordField(pal4::AiPipelineKind::Stunt,80u).empty());
}
struct CombatAiActions::Impl final:pal4::IAiActionTaskRuntime,pal4::IAiDirectActionRuntime,pal4::IAiActionPoolRuntime,pal4::IAiTargetWeightRuntime {
    struct Cursor{std::vector<std::uint32_t> actors;std::size_t pos{};};
    static constexpr std::uint32_t task=0x70000000u;
    CombatAiDecisionOwner& decisions;CombatActorRegistry& actors;CombatActorStateQueries& states;CombatAttackActions& attacks;
    CombatSkillExecution& skills;CombatSkillSystemOwner& system;CombatStageEntry& stage;const OriginalCombatData& data;ActionLog action_log;TargetLog target_log;ICombatAiTaskDomains* domains;const Inventory* inventory;
    std::map<std::uint32_t,Cursor> cursors;std::map<std::uint32_t,std::vector<std::uint32_t>> pools;std::set<std::uint32_t> skill_tasks;
    std::uint32_t next{1u},actor{},unpublished{},last_target{};std::uint8_t error_guard{};bool error_initialized{},building_pool{},last_posted{};CombatAiDecision decision{};
    Impl(CombatAiDecisionOwner& d,CombatActorRegistry& a,CombatActorStateQueries& q,CombatAttackActions& x,CombatSkillExecution& s,
         CombatSkillSystemOwner& y,CombatStageEntry& t,const OriginalCombatData& dbase,ActionLog l,TargetLog n,ICombatAiTaskDomains* owned,const Inventory* stock):decisions(d),actors(a),states(q),attacks(x),skills(s),system(y),stage(t),data(dbase),action_log(std::move(l)),target_log(std::move(n)),domains(owned),inventory(stock){
        if(!action_log || !target_log)throw std::invalid_argument("AI actions require live log services");
    }
    void Task(std::uint32_t t)const{if(!actor || t!=task)throw std::invalid_argument("foreign AI action task");}
    std::uint32_t ReadWord(std::uint32_t a)override{if(actor && a==task+4u)return actor;return decisions.ReadWord(a);}
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::invalid_argument("AI action immutable word");}
    std::uint8_t ReadByte(std::uint32_t a)override{if(a!=0x978b10u)throw std::invalid_argument("AI action byte");return error_guard;}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{if(a!=0x978b10u)throw std::invalid_argument("AI action byte");error_guard=v;}
    float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(ReadWord(a));}
    void PrepareActor(std::uint32_t a)override{if(a!=actor)throw std::invalid_argument("AI action source");(void)system.SkillSystemAddress();(void)skills.Property(a).QueryAiType();}
    std::uint32_t SelectTarget(std::uint32_t t)override{Task(t);decision=decisions.Choose(actor);return decision.property;}
    std::uint32_t RandomNumber()override{return system.Random().Next();}
    void InitializeErrorString()override{error_initialized=true;}
    void RegisterErrorStringCleanup()override{if(!error_initialized)throw std::logic_error("AI enum error string");}
    std::uint8_t AnimationId(std::uint32_t t)override{Task(t);return static_cast<std::uint8_t>(skills.Property(actor).QueryAiType());}
    void LogAction(std::uint32_t t,std::string_view source,std::string_view message,std::uint8_t type)override{Task(t);action_log(actor,source,message,type,ReadWord(decision.property+8u),ReadWord(decision.property+12u));}
    struct Pipeline final:pal4::IAiActionPipelineRuntime,pal4::IAiSkillRecordCandidateRuntime,
        pal4::IAiFixedSkillRuntime,pal4::IAiSkillActionRuntime,pal4::IAiActionTargetSelectionRuntime,
        pal4::IAiCollectedSkillCandidateRuntime {
        struct Record{pal4::AiPipelineKind kind;std::uint32_t id;const OriginalCombatRecord* data;};
        Impl& owner;std::map<std::uint32_t,Record> records;std::uint32_t next_record{0x60000000u};
        // An empty filter means the original PC selection rules.
        using Elements=std::array<bool,5>;
        const Elements* fallback_elements{};
        explicit Pipeline(Impl& p,const Elements* elements=nullptr):owner(p),fallback_elements(elements){}
        std::uint32_t Field(const OriginalCombatRecord& record,std::string_view name)const{const auto* value=record.Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::logic_error("AI skill record missing integer "+std::string(name));return std::get<std::uint32_t>(*value);}
        std::uint32_t ReadWord(std::uint32_t address)override{
            if(address==task+4u)return owner.actor;
            if(address>=owner.actor+896u && address<owner.actor+916u && (address-owner.actor-896u)%4u==0u){
                const auto index=(address-owner.actor-896u)/4u+1u;return Field(owner.actors.Monster(owner.actor).BaseProperties(),"MONSTER_MAGIC_"+std::to_string(index));
            }
            constexpr std::uint32_t recordSize=256u;
            const auto token=address&~(recordSize-1u);
            const auto entry=records.find(token);
            if(entry==records.end())throw std::out_of_range("foreign AI skill record address "+std::to_string(address));
            const auto& record=entry->second;
            const auto offset=address-token;
            const auto field=SkillRecordField(record.kind,offset);
            if(field.empty())throw std::out_of_range("unsupported AI skill record field id="+
                std::to_string(record.id)+" offset="+std::to_string(offset));
            return Field(*record.data,field);
        }
        bool ActorCapability(std::uint32_t a,std::uint32_t code)override{if(a!=owner.actor || code>5u)throw std::invalid_argument("AI skill source capability");return owner.skills.Property(a).CommandAvailability(code)!=0u;}
        const std::map<std::int32_t,OriginalCombatRecord>& Table(pal4::AiPipelineKind kind)const{
            if(kind==pal4::AiPipelineKind::Magic)return owner.data.magic;
            if(kind==pal4::AiPipelineKind::Stunt)return owner.data.stunt;
            throw std::invalid_argument("AI skill kind");
        }
        bool HasSkill(pal4::AiPipelineKind kind,std::uint32_t key)override{return Table(kind).contains(std::bit_cast<std::int32_t>(key));}
        bool HasSkill(pal4::AiPipelineKind kind,std::int32_t key)override{return HasSkill(kind,std::bit_cast<std::uint32_t>(key));}
        std::uint32_t FindSkill(pal4::AiPipelineKind kind,std::uint32_t key)override{const auto& row=Table(kind).at(std::bit_cast<std::int32_t>(key));const auto token=next_record;next_record+=256u;records.emplace(token,Record{kind,key,&row});return token;}
        std::uint32_t FindSkill(pal4::AiPipelineKind kind,std::int32_t key)override{return FindSkill(kind,std::bit_cast<std::uint32_t>(key));}
        bool CanUseSkill(std::uint32_t a,pal4::AiPipelineKind kind,std::uint32_t token)override{
            if(a!=owner.actor)throw std::invalid_argument("AI skill actor");
            const auto& record=records.at(token);if(record.kind!=kind)throw std::invalid_argument("AI skill identity");
            if(owner.actors.Kind(a)==CombatActorKind::player){
                const auto& player=owner.actors.Player(a);
                const auto& collections=player.Collections();
                const bool forbidden=std::find(collections.forbidden.begin(),collections.forbidden.end(),
                    std::bit_cast<std::int32_t>(record.id))!=collections.forbidden.end();
                if(kind==pal4::AiPipelineKind::Magic){
                    if(const auto offer=magic_rules::Offer(*record.data,record.id,player,false,true))
                        return offer->allowed;
                    if(forbidden)return false;
                    const auto element=Field(*record.data,"FELEMENTS");
                    if(element>=collections.indexed.size())return false;
                    if(fallback_elements && (element>=fallback_elements->size() || !(*fallback_elements)[element]))
                        return false;
                    const auto& mastered=collections.indexed[element];
                    const auto cost=std::bit_cast<std::int32_t>(Field(*record.data,"CONSUMED_MP"));
                    return std::binary_search(mastered.begin(),mastered.end(),record.id) && cost<=player.CurrentStat(9u);
                }
                if(forbidden && !mods::rules::bound(stunt_rules::api))return false;
                const auto gate=stunt_rules::Gate(*record.data,record.id,player.HasLearnedStunt(record.id),forbidden);
                if(!gate.allowed)return false;
                const auto quoted=stunt_rules::Quote(*record.data,record.id);
                const auto& row=quoted?*quoted:*record.data;
                if(std::bit_cast<std::int32_t>(Field(row,"CONSUMED_RAGE"))>player.CurrentStat(8u))return false;
                const auto depended=Field(row,"SKILL_DEPENDED");
                if(gate.check_skill && depended){
                    const auto match=[depended](const CombatOwnedSkill& skill){
                        return !skill.tombstone && std::bit_cast<std::uint32_t>(skill.id)==depended;
                    };
                    const auto& skills=player.Skills();
                    if(std::none_of(skills.Timed().begin(),skills.Timed().end(),match) &&
                       std::none_of(skills.Permanent().begin(),skills.Permanent().end(),match))return false;
                }
                if(!owner.inventory)throw std::logic_error("AI Player Stunt requires the live inventory");
                if(std::bit_cast<std::int32_t>(Field(row,"CONSUMED_MONEY"))>owner.inventory->Money())return false;
                const auto required=Field(row,"NEED_PROP_ID");
                if(gate.check_property && required && owner.inventory->HasDefinition(required) && !owner.inventory->Count(required))return false;
                for(unsigned i=1;i<=5;++i){
                    const auto field="SCP_ID_"+std::to_string(i);
                    const auto id=Field(row,field);
                    if(id && owner.inventory->HasDefinition(id) &&
                       std::bit_cast<std::int32_t>(owner.inventory->Count(id))<
                           std::bit_cast<std::int32_t>(Field(row,field+"_NUMBER")))return false;
                }
                return true;
            }
            const auto cost=std::bit_cast<std::int32_t>(Field(*record.data,kind==pal4::AiPipelineKind::Stunt?"CONSUMED_RAGE":"CONSUMED_MP"));
            return cost<=owner.CurrentStat(a,kind==pal4::AiPipelineKind::Stunt?8u:9u);
        }
        std::vector<std::uint32_t> CollectRecords(std::uint32_t collection,std::uint32_t state,pal4::AiPipelineKind kind)override{
            if(collection!=owner.actor+920u || owner.actors.Kind(owner.actor)!=CombatActorKind::player)
                throw std::invalid_argument("AI collected skill source");
            const auto& collections=owner.actors.Player(owner.actor).Collections();
            std::vector<std::uint32_t> result;
            const auto append=[&](std::uint32_t id){
                const auto it=Table(kind).find(std::bit_cast<std::int32_t>(id));
                if(it!=Table(kind).end() && Field(it->second,"AI_CMD_TYPE")==state)result.push_back(FindSkill(kind,id));
            };
            if(kind==pal4::AiPipelineKind::Magic){
                for(const auto& element:collections.indexed)for(const auto id:element)append(id);
            }else if(kind==pal4::AiPipelineKind::Stunt){
                for(const auto id:collections.learned)append(id);
            }else throw std::invalid_argument("AI collected skill kind");
            return result;
        }
        std::uint32_t LookupPipeline(std::uint32_t t,std::uint32_t slot,std::uint32_t mode)override{
            owner.Task(t);
            if(slot==48u)return 0u;
            if(owner.actors.Kind(owner.actor)==CombatActorKind::player){
                if(slot==40u)return pal4::AiCollectedSkillCandidateSelector::SelectIndexedMagic(t,mode,*this);
                if(slot==44u)return pal4::AiCollectedSkillCandidateSelector::SelectFixedStunt(t,mode,*this);
            }else{
                if(slot==40u)return pal4::AiSkillRecordCandidateSelector::SelectMagic(t,mode,*this);
                if(slot==44u)return pal4::AiSkillRecordCandidateSelector::SelectStunt(t,mode,*this);
            }
            throw std::invalid_argument("AI skill lookup slot");
        }
        bool HasFirstProperty(std::uint32_t)override{throw std::logic_error("Monster property pipeline is null");}
        std::string_view PipelineName(std::uint32_t token,pal4::AiPipelineKind kind)override{const auto& record=records.at(token);if(record.kind!=kind)throw std::invalid_argument("AI skill name");const auto* name=record.data->Find("NAME");if(!name || !std::holds_alternative<std::string>(*name))throw std::logic_error("AI skill name missing");return std::get<std::string>(*name);}
        void LogPipeline(std::uint32_t t,std::string_view source,std::string_view message,std::string_view)override{owner.Task(t);owner.target_log(owner.actor,source,message,0u);}
        std::uint32_t SelectCandidate(std::uint32_t t,pal4::AiPipelineKind kind,std::uint32_t token,std::uint32_t property)override{owner.Task(t);const auto& record=records.at(token);if(record.kind!=kind)throw std::invalid_argument("AI candidate kind");return kind==pal4::AiPipelineKind::Magic?pal4::AiSkillAction::SelectMagic(t,token,property,*this):pal4::AiSkillAction::SelectStunt(t,token,property,*this);}
        std::uint32_t RandomNumber()override{return owner.RandomNumber();}
        std::int32_t ConvertToInt(double v)override{return owner.ConvertToInt(v);}
        void ReleaseCandidate(std::uint32_t task)override{if(!owner.domains || !owner.skill_tasks.contains(task))throw std::invalid_argument("foreign AI candidate");owner.domains->Discard(task);owner.skill_tasks.erase(task);}
        std::string_view CandidateName(std::uint32_t task)override{if(!owner.domains || !owner.skill_tasks.contains(task))throw std::invalid_argument("foreign AI candidate");return owner.domains->Name(task);}
        std::uint32_t FallbackNormal(std::uint32_t t,std::uint32_t property)override{return owner.FallbackNormal(t,property);}
        float ReadFloat(std::uint32_t address)override{return owner.ReadFloat(address);}
        std::int32_t ConvertSkillId(float value)override{return owner.ConvertToInt(value);}
        std::string_view SkillName(pal4::AiPipelineKind kind,std::uint32_t record)override{return PipelineName(record,kind);}
        void LogAction(std::uint32_t t,std::string_view source,std::string_view message,std::string_view)override{owner.Task(t);const bool selected=source=="selectStuntUsedPipeline" || source=="selectMagicUsedPipeline";owner.target_log(owner.actor,source,message,selected?owner.last_target:0u);}
        std::uint32_t SelectSkill(pal4::AiPipelineKind kind,std::uint32_t t,std::uint32_t record,std::uint32_t property)override{return SelectCandidate(t,kind,record,property);}
        std::uint32_t TargetCategory(std::uint32_t record,pal4::AiPipelineKind kind)override{const auto& entry=records.at(record);if(entry.kind!=kind)throw std::invalid_argument("AI skill target kind");return ReadWord(record+(kind==pal4::AiPipelineKind::Magic?80u:136u));}
        std::uint32_t SelectTarget(std::uint32_t t,std::uint32_t category,std::uint32_t state,std::uint32_t property,std::uint32_t mode)override{owner.Task(t);if(property!=owner.decision.property)throw std::invalid_argument("AI skill target property");return pal4::AiActionTargetSelection::Select(t,category,state,property,mode,*this);}
        std::string_view TargetName(std::uint32_t actor)override{if(!owner.actors.Contains(actor))throw std::invalid_argument("AI skill target");owner.last_target=actor;return {};}
        std::uint32_t CreateAction(pal4::AiPipelineKind kind,std::uint32_t token,std::uint32_t a,std::uint32_t target)override{if(a!=owner.actor || !target)throw std::invalid_argument("AI skill action operands");const auto& record=records.at(token);if(record.kind!=kind)throw std::invalid_argument("AI skill action kind");if(!owner.domains)throw std::logic_error("Combat AI selected real skill action not bound: "+std::to_string(record.id)+" target="+std::to_string(target));const auto task=owner.domains->CreateSkill(kind==pal4::AiPipelineKind::Magic?CombatAiSkillKind::magic:CombatAiSkillKind::stunt,record.id,a,target);return owner.RememberTask(task);}
        std::uint32_t CreateActorIterator(std::uint32_t a,pal4::AiActorGroup group)override{return owner.CreateActorIterator(a,group);}
        bool IteratorEnd(std::uint32_t i)override{return owner.IteratorEnd(i);}
        std::uint32_t IteratorCurrent(std::uint32_t i)override{return owner.IteratorCurrent(i);}
        void IteratorNext(std::uint32_t i)override{owner.IteratorNext(i);}
        void ReleaseIterator(std::uint32_t i)noexcept override{owner.ReleaseIterator(i);}
        bool IsDead(std::uint32_t a)override{return !owner.IsEligible(a);}
        std::vector<std::uint32_t> BuildPool(std::uint32_t t,std::uint32_t iterator,std::uint32_t mode)override{owner.Task(t);if(owner.building_pool)throw std::logic_error("AI pool reentered");owner.building_pool=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{owner.building_pool};return pal4::AiActionCandidatePool::Build(t,iterator,mode,owner);}
        std::uint32_t SelectTarget(std::uint32_t t,const std::vector<std::uint32_t>& candidates,std::uint32_t property,std::uint32_t,std::uint32_t state)override{owner.Task(t);auto copy=candidates;return pal4::AiTargetWeightSelector::Select(copy,property,state,owner);}
    };
    std::uint32_t DispatchAction(std::uint32_t t,std::uint32_t slot,std::uint32_t property)override{Task(t);if(slot==12u)return pal4::AiDirectAction::NormalAttack(t,property,*this);if(slot==20u)return pal4::AiDirectAction::Flee(t,property,*this);Pipeline p(*this);switch(slot){case 0u:return pal4::AiActionPipeline::SelectCure(t,property,p);case 4u:return pal4::AiActionPipeline::SelectMagicAttack(t,property,p);case 8u:return pal4::AiActionPipeline::SelectOther(t,property,p);case 16u:return pal4::AiActionPipeline::SelectSummon(t,property,p);case 24u:return pal4::AiActionPipeline::SelectReviveMate(t,property,p);case 28u:return pal4::AiFixedSkillAction::Select(t,property,p);default:throw std::logic_error("Combat AI selected action slot invalid");}}
    std::uint32_t RememberTask(std::uint32_t task){if(!task)return 0u;if(!domains || task==unpublished || skill_tasks.contains(task))throw std::logic_error("duplicate AI task identity");try{skill_tasks.insert(task);}catch(...){domains->Discard(task);throw;}return task;}
    bool PostEvent(std::uint32_t value)override{if(!value)return false;if(value==unpublished){unpublished=0;return attacks.RegisterAiAttack(value)!=0u;}if(!domains || !skill_tasks.contains(value))throw std::invalid_argument("foreign AI action");const auto posted=domains->Publish(value);if(posted)skill_tasks.erase(value);return posted;}
    bool ActorCapability(std::uint32_t a,std::uint32_t code)override{if(!building_pool){if(a!=actor || (code!=0u && code!=5u))throw std::invalid_argument("AI source capability");return code==0u?skills.Property(a).AllowsNormalAttack():skills.Property(a).CommandAvailability(5u)!=0u;}return skills.Property(a).AllowsDamage(static_cast<std::int32_t>(code));}
    std::uint32_t CreateCombatFlee(std::uint32_t a)override{if(a!=actor)throw std::invalid_argument("AI flee actor");if(!domains)throw std::logic_error("Combat AI selected real Flee action not bound");return RememberTask(domains->CreateFlee(a));}
    // The PC cure/revive/other pipelines fall straight back to a physical
    // attack. Only reconsider that fallback when every live enemy absorbs it.
    // Leave direct orders, enemy AI, confusion and mixed groups untouched.
    std::uint32_t TryElementalFallback(std::uint32_t t,std::uint32_t property){
        if(actors.Kind(actor)!=CombatActorKind::player || !domains ||
           decision.type==98u || decision.type==99u)return 0u;
        Pipeline::Elements safe;
        safe.fill(true);
        bool found=false;
        for(const auto enemy:stage.Stage()){
            if(!IsEligible(enemy))continue;
            const auto& model=actors.Monster(enemy);
            if(model.CurrentStat(7u)<=0)continue;
            // Same current-property banks as ActorDamageAccessors +416/+440:
            // channel zero is physical, followed by the five elements.
            const auto react=[&](std::uint32_t i){return std::bit_cast<float>(model.CurrentPropertyWord(19u+i));};
            const auto extract=[&](std::uint32_t i){return std::bit_cast<float>(model.CurrentPropertyWord(25u+i));};
            if(extract(0)<1.0f || !skills.Property(enemy).AllowsDamage(3))return 0u;
            found=true;
            for(std::uint32_t i=0;i<safe.size();++i)
                safe[i]=safe[i] && extract(i+1u)<1.0f && react(i+1u)<=0.0f;
        }
        if(!found)return 0u;
        Pipeline offensive(*this,&safe);
        const auto spell=AiCollectedSkillCandidateSelector::SelectIndexedMagic(t,0u,offensive);
        if(!spell)return 0u;
        const auto action=AiSkillAction::SelectMagic(t,spell,property,offensive);
        if(action)target_log(actor,"cbActorAi::doNormalAttackAction","physical immunity: magic",offensive.ReadWord(spell));
        return action;
    }
    std::uint32_t FallbackNormal(std::uint32_t t,std::uint32_t property)override{
        if(const auto action=TryElementalFallback(t,property))return action;
        return pal4::AiDirectAction::NormalAttack(t,property,*this);
    }
    std::uint32_t AcquireActorTargets(std::uint32_t a)override{return CreateActorIterator(a,pal4::AiActorGroup::Enemy);}
    std::uint32_t BuildTargetPool(std::uint32_t t,std::uint32_t i)override{Task(t);if(building_pool)throw std::logic_error("AI pool reentered");building_pool=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{building_pool};auto values=pal4::AiActionCandidatePool::Build(t,i,0u,*this);const auto id=next++;pools.emplace(id,std::move(values));return id;}
    void ReleaseActorTargets(std::uint32_t i)override{ReleaseIterator(i);}
    std::uint32_t SelectCombatTarget(std::uint32_t t,std::uint32_t p,std::uint32_t property)override{Task(t);if(property!=decision.property)throw std::invalid_argument("AI target property");last_target=pal4::AiTargetWeightSelector::Select(pools.at(p),property,0u,*this);return last_target;}
    void ReleaseTargetPool(std::uint32_t p)override{if(pools.erase(p)!=1u)throw std::invalid_argument("AI target pool");}
    std::string_view TargetName(std::uint32_t a)override{if(a!=last_target || !actors.Contains(a))throw std::invalid_argument("AI target name");return {};}
    void LogAction(std::uint32_t t,std::string_view source,std::string_view message,std::string_view)override{Task(t);target_log(actor,source,message,last_target);}
    std::uint32_t CreateCombatAction(std::uint32_t a,std::uint32_t target,std::uint32_t flags)override{if(a!=actor || flags || unpublished)throw std::invalid_argument("AI attack operands");unpublished=attacks.CreateAiAttack(a,target);return unpublished;}
    std::uint32_t ActorAnimationId(std::uint32_t a)override{return skills.Property(a).QueryAiType();}
    std::uint32_t CreateActorIterator(std::uint32_t a,pal4::AiActorGroup group)override{if(!actors.Contains(a))throw std::invalid_argument("AI iterator actor");const bool player=(actors.Kind(a)==CombatActorKind::player)!=(group==pal4::AiActorGroup::Enemy);const auto id=next++;cursors.emplace(id,Cursor{player?stage.PlayerStage():stage.Stage(),0u});return id;}
    void IteratorReset(std::uint32_t i)override{cursors.at(i).pos=0;}
    bool IteratorEnd(std::uint32_t i)override{const auto& c=cursors.at(i);return c.pos>=c.actors.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{const auto& c=cursors.at(i);return c.actors.at(c.pos);}
    void IteratorNext(std::uint32_t i)override{auto& c=cursors.at(i);if(c.pos>=c.actors.size())throw std::out_of_range("AI iterator");++c.pos;}
    void ReleaseIterator(std::uint32_t i)noexcept override{cursors.erase(i);}
    bool IsEligible(std::uint32_t a)override{return states.SecondaryState(a)!=3u;}
    std::int32_t ConvertToInt(double v)override{return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(pal4::TruncateSkillFloat(v)));}
    std::int32_t CurrentStat(std::uint32_t a,std::uint32_t i)override{return actors.Kind(a)==CombatActorKind::player?actors.Player(a).CurrentStat(i):actors.Monster(a).CurrentStat(i);}
    std::int32_t MaxStat(std::uint32_t a,std::uint32_t i)override{return std::bit_cast<std::int32_t>(skills.Property(a).QueryStat(i));}
    std::int32_t ActorSelector(std::uint32_t a)override{return actors.Kind(a)==CombatActorKind::player?std::bit_cast<std::int32_t>(actors.Player(a).RoleId()):actors.Monster(a).Id();}
};
CombatAiActions::CombatAiActions(CombatAiDecisionOwner& d,CombatActorRegistry& a,CombatActorStateQueries& q,CombatAttackActions& x,CombatSkillExecution& s,CombatSkillSystemOwner& y,CombatStageEntry& t,const OriginalCombatData& data,ActionLog l,TargetLog n,ICombatAiTaskDomains* domains,const Inventory* inventory):impl_(std::make_unique<Impl>(d,a,q,x,s,y,t,data,std::move(l),std::move(n),domains,inventory)){}
CombatAiActions::~CombatAiActions()=default;
void CombatAiActions::Process(std::uint32_t actor){auto& p=*impl_;if(p.actor || !p.cursors.empty() || !p.pools.empty() || p.unpublished || !p.skill_tasks.empty())throw std::logic_error("Combat AI reentered");auto lease=p.actors.Retain(actor);p.actor=actor;p.last_target=0;p.last_posted=false;p.decision={};
    struct Guard{Impl& p;~Guard(){p.actor=0;}} guard{p};
    try{p.last_posted=pal4::AiActionTask::Process(Impl::task,p);while(!p.skill_tasks.empty()){const auto task=*p.skill_tasks.begin();p.domains->Discard(task);p.skill_tasks.erase(task);}}
    catch(...){if(p.unpublished){p.attacks.DiscardAiAttack(p.unpublished);p.unpublished=0;}while(!p.skill_tasks.empty()){const auto task=*p.skill_tasks.begin();p.domains->Discard(task);p.skill_tasks.erase(task);}throw;}
}
bool CombatAiActions::LastActionPosted()const noexcept{return impl_->last_posted;}
}
