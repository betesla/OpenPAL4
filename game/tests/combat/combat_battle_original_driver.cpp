#include "combat_player_ready.h"
#include "core/combat/combat_action_end_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_frame_runtime.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_actor_turn_services.h"
#include "core/combat/combat_ai_actions.h"
#include "core/combat/combat_ai_catalog.h"
#include "core/combat/combat_ai_decision.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_ready_owner.h"
#include "core/combat/combat_monster_turn_state.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/combat/combat_stunt_actor_events.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/stats_actors.h"
#include "core/combat/game_stats.h"
#include "core/combat/system_owner.h"
#include "core/effects/effect_playback.h"
#include "core/resources/original_database.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <filesystem>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace pal4::portable {
// Drives the live encounter with the original manager and Player command path.
// Returns the actual combat_over result; teardown and scene transition belong
// to the same host that owns the already assembled Combat scene.
std::uint32_t DriveOriginalCombatBattle(const std::filesystem::path& game_data,
    CombatStartOwner& start,ChapterCombatSystemOwner& system,CombatActorStateQueries& states,
    CombatJointEventOwner& joint,CombatSkillExecution& execution,CombatSkillSystemOwner& skills,
    CombatAttackActions& attacks,CombatCommandSelection& commands,CombatTargetCommandOwner& targets,
    CombatPhysicalServices& physical,CombatFendOffServices& fend,EffectPlayback& effects,
    ChapterCombatStatsActors& stats,CombatActorActionEvents& actor_events,NativeScriptEventRouter& router,
    RandomNumberGenerator& random,CombatActorStartMotion& motion,CombatDeathStateReset& death_reset,
    const CombatFormulaCatalog& formulas,const std::function<void()>& sync_actor_effects,
    CombatPlayerStateEvents& player_events,CombatMonsterStateEvents& monster_events,
    ICombatNormalAttackActorServices& actor_services,ICombatReactionTasks& reactions,
    CombatActorEffectOwner& actor_effects,CombatDeadTaskDomain& deaths,float& frame_scale,CombatActorFrameRuntime* actor_frame,
    ICombatDeathExitServices& death_services,ChapterCombatGameStats& game_stats){
    auto* stage=start.StageEntry();if(!stage || !sync_actor_effects || stage->PlayerStage().empty() || stage->Stage().size()!=2u)
        throw std::invalid_argument("original Combat battle requires live M01 actors and effects");
    auto& actors=start.Registry();auto& manager=start.ManagerEvents();
    execution.BindActorEffects(actor_effects);
    struct SkillEffectsBinding{CombatSkillExecution& execution;CombatActorEffectOwner& effects;~SkillEffectsBinding(){execution.UnbindActorEffects(effects);}} skill_effects_binding{execution,actor_effects};
    for(const auto id:stage->Stage())if(actors.Monster(id).Id()!=2501)throw std::invalid_argument("original M01 encounter identity");
    stats.BindJointEvents(joint);
    struct JointStatsBinding{ChapterCombatStatsActors& stats;CombatJointEventOwner& joint;~JointStatsBinding(){stats.UnbindJointEvents(joint);}} joint_stats_binding{stats,joint};
    const auto database=ReadOriginalDatabasePackage(game_data);const auto data=ReadOriginalCombatData(database);CombatAiCatalog catalog(database);
    CombatStuntActorEvents stunt_events(actors,execution,stats,actor_services);
    CombatStuntActionDependencies stunt_deps{system,actors,skills,execution,actor_events,stunt_events,player_events,monster_events,
        actor_services,reactions,actor_effects,motion,states,effects,attacks.MessageActions(),physical.Messages(),router,attacks.TaskQueue(),data,frame_scale,
        {},[&](auto actor,auto flags){motion.Update(actor,flags);},
        [&](auto actor,auto cause){return deaths.Create(actor,cause);},
        [&](auto dead,auto next,auto& owner){deaths.AttachSuccessor(dead,next,owner);},
        [&](auto dead){deaths.Cancel(dead);},[&](auto task){return attacks.TaskQueue().Register(task);},
        [&](auto source,auto skill,auto target){const auto hp=actors.Kind(target)==CombatActorKind::player?actors.Player(target).CurrentStat(7u):actors.Monster(target).CurrentStat(7u);std::cout<<"Stunt impact source="<<source<<" target="<<target<<" skill="<<skill<<" target_hp="<<hp<<" source_rage="<<actors.Monster(source).CurrentStat(8u)<<" rng_index="<<random.Index()<<'\n';},
        [&](auto source){std::cout<<"Stunt completed source="<<source<<" rng_index="<<random.Index()<<'\n';}};
    CombatStuntActions stunt(std::move(stunt_deps));
    struct StuntQueueGuard{CombatAttackActions& attacks;~StuntQueueGuard(){attacks.Clear();}} stunt_queue_guard{attacks};
    CombatAiDecisionOwner decisions(catalog,actors,states,execution,*stage,manager,
        [](auto actor,auto source,auto,const AiActorStateLog& d){std::cout<<"AI state actor="<<actor<<" source="<<source<<" state="<<d.state<<'\n';},
        [](auto id){std::cout<<"AI missing record="<<id<<'\n';});
    CombatAiActions ai(decisions,actors,states,attacks,execution,skills,*stage,data,
        [&](auto actor,auto,auto name,auto type,auto team,auto enemy){std::cout<<"AI actor="<<actor<<" type="<<unsigned(type)<<" team="<<team<<" enemy="<<enemy<<" branch="<<name<<" rng_index="<<random.Index()<<'\n';},
        [](auto actor,auto,auto message,auto target){std::cout<<"AI actor="<<actor<<" event="<<message<<" target="<<target<<'\n';},&stunt);
    CombatMonsterReadyOwner monster_ready(system,actors,states,joint,execution,*stage,manager,router,ai);
    CombatSystemManagerAoERuntime rates(actors,manager,formulas,random,
        [](std::uint32_t)->std::int32_t{throw std::logic_error("unexpected Combat StartType during battle frame");});
    CombatActorTurnState player_state(actors,manager,motion,execution,death_reset);
    CombatMonsterTurnState monster_state(actors,manager,motion,execution,death_reset);
    CombatActorTurnServices turns(actors,manager,system,motion,rates,joint,player_state,&monster_state);
    ChapterCombatPlayerReady player_ready(start,system,execution,motion,joint,router,
        [&](std::uint32_t token){if(!joint.OwnsActor(token))throw std::invalid_argument("foreign Combat Player ready payload");return joint.DecodeActor(token);});
    CombatActionEndOwner outcome(system,start,actor_events,states,turns,manager,router);
    outcome.BindDeath(stats,death_services);
    game_stats.Subscribe();
    std::optional<std::uint32_t> result;unsigned hits{},misses{},stunts{},ends{},death_count{},commands_sent{};
    const auto over=router.Subscribe(router.Key("combat_over"),3u,[&](std::uint32_t p){if(result)throw std::logic_error("duplicate Combat outcome");result=system.Memory().ReadDword(p);});
    const auto stop=router.Subscribe(router.Key("stop_select_target"),2u,[&](std::uint32_t){player_ready.ResetControl();});
    const auto hit=router.Subscribe(router.Key("ae_physical_attack"),1u,[&](std::uint32_t p){if(stats.OwnsCurrentPayload(p))++hits;});
    const auto miss=router.Subscribe(router.Key("ae_attack_missed"),1u,[&](std::uint32_t p){if(stats.OwnsCurrentPayload(p))++misses;});
    const auto stunt_event=router.Subscribe(router.Key("ae_stunt"),1u,[&](std::uint32_t p){
        if(stats.OwnsCurrentPayload(p)){
            const auto record=system.Memory().ReadDword(p+8u);
            if(!stunt.OwnsRecord(record) || stunt.OwnsRecord(0u) || !system.Memory().ReadDword(record+12u))
                throw std::logic_error("Stunt event lost its live original record or name");
            ++stunts;
        }
    });
    const auto end=router.Subscribe(router.Key("ae_end_action"),1u,[&](std::uint32_t p){if(actor_events.OwnsCurrentPayload(p))++ends;});
    const auto dead=router.Subscribe(router.Key("ae_become_dead"),1u,[&](std::uint32_t p){if(stats.OwnsCurrentPayload(p))++death_count;});
    struct Subscriptions{NativeScriptEventRouter& r;std::uint32_t a,b,c,d,e,f,g;~Subscriptions(){(void)r.Unsubscribe(a);(void)r.Unsubscribe(b);(void)r.Unsubscribe(c);(void)r.Unsubscribe(d);(void)r.Unsubscribe(e);(void)r.Unsubscribe(f);(void)r.Unsubscribe(g);}} subscriptions{router,over,stop,hit,miss,stunt_event,end,dead};
    manager.BindFrame(turns);struct FrameBinding{CombatSystemManagerEvents& manager;~FrameBinding(){manager.UnbindFrame();}} frame_binding{manager};
    constexpr float step=1.f/60.f;constexpr unsigned limit=36000u;
    std::cout<<(actor_frame?"Combat battle frame mode=actor_runtime\n":"Combat battle frame mode=diagnostic\n");
    for(unsigned frame=0;frame<limit;++frame){
        sync_actor_effects();physical.SyncAttachments();fend.SyncAttachments();effects.Advance(step);
        if(actor_frame){actor_frame->Advance(step);(void)manager.DispatchFrame(step);}
        else{
            attacks.Update(step);
            (void)manager.DispatchFrame(step);
            for(const auto id:stage->PlayerStage())actors.Player(id).Playback().Advance(step);
            for(const auto id:stage->Stage())actors.Monster(id).Playback().Advance(step);
        }
        if(player_ready.ControlStarted() && !attacks.Queued()){
            const auto actor=player_ready.ControlActor();if(!actor)throw std::logic_error("Combat ready control actor missing");
            commands.DispatchAttack(actor);++commands_sent;
            if(targets.Active()){
                bool found=false;for(const auto target:targets.Candidates())if(targets.IsValidTarget(target)){targets.Select(target);found=true;break;}
                if(!found)throw std::logic_error("Combat Player has no valid attack target");
                targets.Confirm();
            }
        }
        if(result && !attacks.Queued()){
            std::cout<<"Combat outcome="<<*result<<" frames="<<frame<<" commands="<<commands_sent<<" hits="<<hits<<" misses="<<misses<<" stunts="<<stunts<<" ends="<<ends<<" deaths="<<death_count<<" rng_index="<<random.Index()<<'\n';
            if(*result==1u){for(const auto id:stage->Stage())if(actors.Monster(id).FacetState()!=4u || actors.Monster(id).CurrentStat(7u)>0)throw std::logic_error("Combat victory did not reflect both Monster deaths");}
            outcome.Close();return *result;
        }
    }
    throw std::runtime_error("original Combat battle frame limit reached without combat_over");
}
}
