#include "core/combat/battle_flow.h"
#include "core/combat/battle_session.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_action_end_owner.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_actor_turn_services.h"
#include "core/combat/combat_ai_catalog.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/original_combat_data.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_magic_actions.h"
#include "core/combat/combat_magic_actor_events.h"
#include "core/combat/combat_monster_ready_owner.h"
#include "core/combat/combat_monster_turn_state.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_property_actions.h"
#include "core/combat/combat_property_terminal.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_damage_provider.h"
#include "core/inventory/inventory.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/combat/combat_stunt_actor_events.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"
#include "core/combat/combat_task_queue.h"
#include "core/session/game_data_magic_behavior.h"
#include <stdexcept>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <utility>

namespace pal4::portable {
struct ChapterCombatBattleFlow::Impl {
    ChapterCombatBattleFlowInputs in;CombatActorRegistry& actors;CombatStageEntry& stage;
    CombatSystemManagerEvents& manager;CombatSkillExecution& execution;CombatActorStartMotion& motion;
    CombatAiCatalog catalog;
    std::unique_ptr<CombatStuntActorEvents> stunt_events;std::unique_ptr<CombatStuntActions> stunt;
    std::unique_ptr<CombatMagicActorEvents> magic_events;std::unique_ptr<CombatNormalAttackProbability> probability;
    std::unique_ptr<CombatMagicActions> magic;
    std::unique_ptr<CombatPropertyActions> property;
    std::unique_ptr<CombatSkillDamageProvider> skill_damage;
    struct Domains final:ICombatAiTaskDomains {
        CombatStuntActions& stunt;CombatMagicActions& magic;CombatTaskQueue& queue;
        Domains(CombatStuntActions& s,CombatMagicActions& m,CombatTaskQueue& q):stunt(s),magic(m),queue(q){}
        std::uint32_t CreateSkill(CombatAiSkillKind kind,std::uint32_t skill,std::uint32_t source,std::uint32_t target)override{return kind==CombatAiSkillKind::magic?magic.Create(skill,source,target):stunt.CreateSkill(kind,skill,source,target);}
        std::uint32_t CreateFlee(std::uint32_t source)override{return stunt.CreateFlee(source);}
        std::string_view Name(std::uint32_t task)override{if(magic.Owns(task))return magic.Name(task);if(stunt.Owns(task))return stunt.Name(task);throw std::invalid_argument("foreign AI skill task");}
        bool Publish(std::uint32_t task)override{if(magic.Owns(task))return queue.Register(task)!=0u;if(stunt.Owns(task))return stunt.Publish(task);throw std::invalid_argument("foreign AI skill task");}
        void Discard(std::uint32_t task)override{if(magic.Owns(task))magic.Discard(task);else if(stunt.Owns(task))stunt.Discard(task);else throw std::invalid_argument("foreign AI skill task");}
    };
    std::unique_ptr<Domains> domains;
    std::unique_ptr<CombatAiDecisionOwner> decisions;std::unique_ptr<CombatAiActions> ai;
    std::unique_ptr<CombatMonsterReadyOwner> monster_ready;
    std::unique_ptr<CombatSystemManagerAoERuntime> rates;
    std::unique_ptr<CombatActorTurnState> player_turn;std::unique_ptr<CombatMonsterTurnState> monster_turn;
    std::unique_ptr<CombatActorTurnServices> turns;std::unique_ptr<CombatActionEndOwner> outcome;
    bool frame_bound{},magic_command_bound{},selection_bound{},stunt_command_bound{},stunt_selection_bound{},property_command_bound{},property_selection_bound{},loot_bound{},outcome_targets_bound{},closed{};
    const OriginalCombatRecord* MagicRecord(std::uint32_t id)const{const auto it=in.data.magic.find(std::bit_cast<std::int32_t>(id));return it==in.data.magic.end()?nullptr:&it->second;}
    std::uint32_t MagicNumber(std::uint32_t id,std::string_view name)const{const auto* row=MagicRecord(id);if(!row)throw std::invalid_argument("unknown Magic command");const auto* value=row->Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::invalid_argument("invalid Magic command field");return std::get<std::uint32_t>(*value);}
    const OriginalCombatRecord* StuntRecord(std::uint32_t id)const{const auto it=in.data.stunt.find(std::bit_cast<std::int32_t>(id));return it==in.data.stunt.end()?nullptr:&it->second;}
    std::uint32_t StuntNumber(std::uint32_t id,std::string_view name)const{const auto* row=StuntRecord(id);if(!row)throw std::invalid_argument("unknown Stunt command");const auto* value=row->Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::invalid_argument("invalid Stunt command field");return std::get<std::uint32_t>(*value);}
    bool ValidMagic(std::uint32_t id)const{
        if(!MagicRecord(id))return false;
        struct Runtime final:IGameDataMagicBehaviorRuntime{
            const Impl& owner;std::uint32_t id;
            Runtime(const Impl& p,std::uint32_t value):owner(p),id(value){}
            std::int32_t ReadWord(std::uint32_t a)override{if(a!=0x1048u)throw std::out_of_range("Magic validation field");return std::bit_cast<std::int32_t>(owner.MagicNumber(id,"ATTACHED_SKILL"));}
            void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic validation write");}
            std::uint32_t GameDatabase()override{return 1u;}
            bool HasSkill(std::uint32_t db,std::int32_t skill)override{if(db!=13u)throw std::logic_error("Magic Skill catalog");return owner.in.data.skills.contains(skill);}
            std::uint32_t FindSkill(std::uint32_t db,std::int32_t skill)override{return HasSkill(db,skill)?std::bit_cast<std::uint32_t>(skill):0u;}
        } runtime{*this,id};
        return GameDataMagicBehavior::ResolveAttachedSkill(0x1000u,runtime)!=0u;
    }
    static CombatStageEntry& Stage(CombatStartOwner& start){auto* stage=start.StageEntry();if(!stage)throw std::logic_error("Combat flow requires staged actors");return *stage;}
    explicit Impl(ChapterCombatBattleFlowInputs value)
        :in(std::move(value)),actors(in.start.Registry()),stage(Stage(in.start)),manager(in.start.ManagerEvents()),
         execution(in.factory.Skills()),motion(in.factory.Motion()),catalog(in.database){
        auto& battle=in.battle;auto& queue=battle.Attacks().TaskQueue();
        if(queue.Count() || queue.IsDispatching() || !execution.UsesActorEffects(in.actor_effects) ||
           !in.decision_log || !in.missing_log || !in.action_log || !in.target_log)
            throw std::invalid_argument("Combat flow requires idle queue, bound actor effects and AI log services");
        try{
            const bool traceStunt=std::getenv("PAL4_TRACE_COMBAT_STUNT")!=nullptr;
            execution.BindOutcomeTargets(stage);outcome_targets_bound=true;
            if(in.inventory){
                execution.BindLootInventory(
                    [inventory=in.inventory,traceStunt](auto id,auto count){
                        inventory->Add(id,count);
                        if(traceStunt)std::clog<<"combat stolen item="<<id<<" delta="<<count<<" total="<<inventory->Count(id)<<'\n';
                    },
                    [inventory=in.inventory,traceStunt](auto value){
                        (void)inventory->AdjustMoney(value);
                        if(traceStunt)std::clog<<"combat stolen money delta="<<value<<" total="<<inventory->Money()<<'\n';
                    });
                loot_bound=true;
            }
            skill_damage=std::make_unique<CombatSkillDamageProvider>(execution,in.skills,actors,in.start.Roster(),in.formulas);
            stunt_events=std::make_unique<CombatStuntActorEvents>(actors,execution,battle.Stats(),battle.ActorServices());
            CombatStuntActionDependencies deps{in.system,actors,in.skills,execution,battle.ActorEvents(),*stunt_events,
                in.player_events,in.factory.MonsterEvents(),battle.ActorServices(),battle.Reactions(),in.actor_effects,motion,
                battle.States(),in.effects,battle.Attacks().MessageActions(),battle.Physical().Messages(),in.router,queue,in.data,battle.FrameScale(),
                [this](auto actor){actors.Player(actor).Cache().RestoreRequestedModel(in.router,[this]{(void)in.skills.SkillSystemAddress();});},
                [this](auto actor,auto flags){motion.Update(actor,flags);},
                [this](auto actor,auto cause){return in.battle.Deaths().Create(actor,cause);},
                [this](auto dead,auto next,auto& owner){in.battle.Deaths().AttachSuccessor(dead,next,owner);},
                [this](auto dead){in.battle.Deaths().Cancel(dead);},
                [this](auto task){return in.battle.Attacks().TaskQueue().Register(task);},{},{},
                in.inventory,&stage,&in.formulas,
                [this](auto actor,auto cause){in.battle.DeathLifecycle().BecomeDead(actor,cause);}};
            magic_events=std::make_unique<CombatMagicActorEvents>(actors,execution,battle.Stats(),battle.ActorServices());
            probability=std::make_unique<CombatNormalAttackProbability>(actors,in.formulas,in.skills);
            magic=std::make_unique<CombatMagicActions>(CombatMagicActionDependencies{deps,*magic_events,*probability,stage,in.formulas,
                [this](auto actor,auto cause){in.battle.DeathLifecycle().BecomeDead(actor,cause);}});
            battle.Commands().BindResourceCommand(CombatActionKind::Magic,[this](auto id){return ValidMagic(id) && magic->SupportsNormal(id);},[this](auto id){return MagicNumber(id,"TARGET");},[this](auto id){return MagicNumber(id,"AI_CMD_TYPE");},[this](auto actor,auto id){return magic->CanPlayerUse(id,actor);});selection_bound=true;
            battle.Attacks().BindMagicCommand([this](auto id){return MagicRecord(id)!=nullptr;},[this](auto id,auto source,auto target){return magic->Create(id,source,target);},[this](auto task){return magic->Owns(task);},[this](auto task){magic->Discard(task);});magic_command_bound=true;
            if(in.inventory){
                auto* world=in.start.WorldScene();
                property=std::make_unique<CombatPropertyActions>(CombatPropertyActionDependencies{deps,in.database,battle.Stats(),world?&world->Source():nullptr,true});
                battle.Commands().BindResourceCommand(CombatActionKind::Property,[this](auto id){return property->Supports(id);},[this](auto id){return property->Record(id)->target;},[this](auto id){return property->Record(id)->ai_type;},[this](auto actor,auto id){return property->CanPlayerUse(id,actor);});property_selection_bound=true;
                battle.Attacks().BindResourceAction(CombatActionKind::Property,[this](auto id){return property->Supports(id);},[this](auto id,auto source,auto target){return property->Create(id,source,target);},[this](auto task){return property->Owns(task);},[this](auto task){property->Discard(task);});property_command_bound=true;
                battle.Attacks().BindPropertyRepeat([this](auto actor,auto id){return property->CanPlayerUse(id,actor);});
            }
            if(traceStunt){
                deps.observe_impact=[](auto actor,auto skill,auto target){
                    std::clog<<"combat stunt impact actor="<<actor<<" skill="<<skill<<" target="<<target<<'\n';
                };
                deps.observe_completion=[](auto actor){std::clog<<"combat stunt completed actor="<<actor<<'\n';};
            }
            stunt=std::make_unique<CombatStuntActions>(std::move(deps));
            battle.Commands().BindResourceCommand(CombatActionKind::Stunt,[this](auto id){return StuntRecord(id)!=nullptr;},[this](auto id){return StuntNumber(id,"TARGET");},[this](auto id){return StuntNumber(id,"AI_CMD_TYPE");},[this](auto actor,auto id){return stunt->CanPlayerUse(id,actor);});stunt_selection_bound=true;
            battle.Attacks().BindResourceAction(CombatActionKind::Stunt,[this](auto id){return StuntRecord(id)!=nullptr;},[this](auto id,auto source,auto target){return stunt->CreateSkill(CombatAiSkillKind::stunt,id,source,target);},[this](auto task){return stunt->Owns(task);},[this](auto task){stunt->Discard(task);});stunt_command_bound=true;
            battle.Attacks().BindStuntRepeat([this](auto source,auto id){return stunt->CanPlayerUse(id,source);});
            domains=std::make_unique<Domains>(*stunt,*magic,queue);
            decisions=std::make_unique<CombatAiDecisionOwner>(catalog,actors,battle.States(),execution,stage,manager,in.decision_log,in.missing_log);
            ai=std::make_unique<CombatAiActions>(*decisions,actors,battle.States(),battle.Attacks(),execution,in.skills,stage,in.data,in.action_log,in.target_log,domains.get(),in.inventory);
            monster_ready=std::make_unique<CombatMonsterReadyOwner>(in.system,actors,battle.States(),battle.Joint(),execution,stage,manager,in.router,*ai);
            rates=std::make_unique<CombatSystemManagerAoERuntime>(actors,manager,in.formulas,in.random,
                [](std::uint32_t)->std::int32_t{throw std::logic_error("Combat StartType payload is unavailable during battle");});
            const CombatTurnDeathBindings turn_death{&battle.ActorEvents(),&battle.Deaths()};
            player_turn=std::make_unique<CombatActorTurnState>(actors,manager,motion,execution,battle.DeathReset(),turn_death);
            monster_turn=std::make_unique<CombatMonsterTurnState>(actors,manager,motion,execution,battle.DeathReset(),turn_death);
            turns=std::make_unique<CombatActorTurnServices>(actors,manager,in.system,motion,*rates,battle.Joint(),*player_turn,monster_turn.get());
            outcome=std::make_unique<CombatActionEndOwner>(in.system,in.start,battle.ActorEvents(),battle.States(),*turns,manager,in.router);
            manager.BindFrame(*turns);frame_bound=true;
        }catch(...){try{Close();}catch(...){std::terminate();}throw;}
    }
    void Close(){
        if(closed)return;
        if(frame_bound){manager.UnbindFrame();frame_bound=false;}
        outcome.reset();monster_ready.reset();
        if(stunt || magic || property)in.battle.Attacks().TaskQueue().Clear();
        if(outcome_targets_bound){execution.UnbindOutcomeTargets(stage);outcome_targets_bound=false;}
        skill_damage.reset();
        if(loot_bound){execution.UnbindLootInventory();loot_bound=false;}
        if(magic_command_bound){in.battle.Attacks().UnbindMagicCommand();magic_command_bound=false;}
        if(selection_bound){in.battle.Commands().UnbindMagic();selection_bound=false;}
        if(stunt_command_bound){in.battle.Attacks().UnbindResourceAction(CombatActionKind::Stunt);stunt_command_bound=false;}
        if(stunt_selection_bound){in.battle.Commands().UnbindResourceCommand(CombatActionKind::Stunt);stunt_selection_bound=false;}
        if(property_command_bound){in.battle.Attacks().UnbindResourceAction(CombatActionKind::Property);property_command_bound=false;}
        if(property_selection_bound){in.battle.Commands().UnbindResourceCommand(CombatActionKind::Property);property_selection_bound=false;}
        ai.reset();decisions.reset();domains.reset();
        if(stunt)stunt->Close();
        if(magic)magic->Close();
        if(property)property->Close();
        stunt.reset();magic.reset();property.reset();probability.reset();magic_events.reset();stunt_events.reset();
        closed=true;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
ChapterCombatBattleFlow::ChapterCombatBattleFlow(ChapterCombatBattleFlowInputs in):impl_(std::make_unique<Impl>(std::move(in))){}
ChapterCombatBattleFlow::~ChapterCombatBattleFlow()=default;
void ChapterCombatBattleFlow::BindDeath(ICombatDeathExitServices& services){impl_->outcome->BindDeath(impl_->in.battle.Stats(),services);}
void ChapterCombatBattleFlow::ProcessPlayerAi(std::uint32_t actor){
    auto& p=*impl_;
    if(p.closed || !p.ai || p.actors.Kind(actor)!=CombatActorKind::player)
        throw std::logic_error("Player AI requires a live battle actor");
    p.ai->Process(actor);
}
CombatMagicActions& ChapterCombatBattleFlow::Magic(){if(impl_->closed || !impl_->magic)throw std::logic_error("Combat Magic domain is closed");return *impl_->magic;}
CombatStuntActions& ChapterCombatBattleFlow::Stunt(){if(impl_->closed || !impl_->stunt)throw std::logic_error("Combat Stunt domain is closed");return *impl_->stunt;}
CombatPropertyActions* ChapterCombatBattleFlow::Property() noexcept{return impl_->closed?nullptr:impl_->property.get();}
void ChapterCombatBattleFlow::Close(){impl_->Close();}
}
