#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_actor_frame_runtime.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_manager_preview_events.h"
#include "render/librw/librw_combat_screen_catalog.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_actor_death_lifecycle.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/stats_actors.h"
#include "core/combat/game_stats.h"
#include "core/combat/system_owner.h"
#include "core/effects/effect_playback.h"
#include "media/audio/sound.h"
#include "core/base/random_number_generator.h"
#include "core/characters/native_player_basic_field_schema.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>
#include <iostream>
#include <cstdlib>
#ifdef PAL4_COMBAT_END_HOST_TEST
#include "combat_end_original_graphics.h"
#include "combat_start_original_input.h"
#include "combat_start_original_prepare.h"
#include "chapter_combat_actor_visuals.h"
#include "chapter_combat_ui.h"
#include "../../app/combat/actor_visual_events.h"
#include "combat_host_services.h"
#include "core/combat/cold_owner.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/death_exit_services.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_target_input_owner.h"
#include "core/effects/render_backend.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_scene_render.h"
#include "core/scene/arena_source.h"
#include "render/librw/librw_combat_matfx.h"
#include "ui/cegui/cegui_system_initializer.h"
#include "core/combat/combat_system_start_render.h"
#endif

void TestOriginalCombatMutexSkill(pal4::portable::CombatActorRegistry&,pal4::portable::CombatSkillExecution&,
    pal4::portable::CombatSkillSystemOwner&,pal4::portable::CombatDeathStateReset&,
    pal4::portable::CombatMonsterStateEvents&,pal4::NativeScriptEventRouter&,std::uint32_t);
namespace pal4::portable {
class GameDataEntries;class Inventory;struct OriginalDatabaseCatalogs;struct UpgradeRecord;
void TestOriginalMonsterTurn(const std::filesystem::path&,ChapterCombatSystemOwner&,
    CombatActorRegistry&,CombatActorStateQueries&,CombatStageEntry&,CombatSystemManagerEvents&,
    CombatJointEventOwner&,CombatSkillExecution&,CombatSkillSystemOwner&,CombatAttackActions&,
    CombatPhysicalServices&,CombatFendOffServices&,EffectPlayback&,ChapterCombatStatsActors&,
    CombatActorActionEvents&,NativeScriptEventRouter&,RandomNumberGenerator&,CombatActorStartMotion&,
    CombatDeathStateReset&,const CombatFormulaCatalog&,const std::function<void()>&);
void TestOriginalPhysicalFlow(CombatActorRegistry&,NativeScriptEventRouter&,ChapterCombatStatsActors&,
    CombatActorActionEvents&,CombatCommandSelection&,CombatTargetCommandOwner&,CombatAttackActions&,
    CombatPhysicalServices&,CombatFendOffServices&,EffectPlayback&,const std::function<void()>&,
    ICombatNormalAttackActorServices&,RandomNumberGenerator&,
    std::uint32_t,std::uint32_t);
#ifdef PAL4_COMBAT_END_HOST_TEST
void TestCombatPlayerDeathLifecycle(CombatActorDeathLifecycle&,CombatActorRegistry&,
    CombatSystemManagerEvents&,ChapterCombatStatsActors&,ChapterCombatSystemOwner&,
    NativeScriptEventRouter&,std::uint32_t,std::uint32_t);
void TestOriginalMagicContract(CombatStartOwner&,ChapterCombatSystemOwner&,CombatSkillExecution&,CombatSkillSystemOwner&,
    CombatAttackActions&,CombatCommandSelection&,CombatTargetCommandOwner&,CombatPhysicalServices&,EffectPlayback&,ChapterCombatStatsActors&,CombatActorActionEvents&,
    CombatPlayerStateEvents&,CombatMonsterStateEvents&,ICombatNormalAttackActorServices&,ICombatReactionTasks&,
    CombatActorEffectOwner&,CombatActorStartMotion&,CombatDeadTaskDomain&,const CombatFormulaCatalog&,const OriginalCombatData&,
    NativeScriptEventRouter&,float&,const std::function<void(float)>&);
EffectPlayback::Handle TestOriginalCombatResultActions(CombatStartOwner&,ChapterCombatSystemOwner&,CombatSkillSystemOwner&,
    CombatAttackActions&,CombatReactionOwner&,CombatFendOffServices&,CombatActorActionEvents&,
    CombatActorStartMotion&,CombatActorEffectOwner&,EffectPlayback&,NativeScriptEventRouter&,
    RandomNumberGenerator&,const std::function<void(float)>&);
void VerifyOriginalCombatSystemEnd(CombatStartOwner&,ChapterCombatSystemOwner&,CombatActorStartFactory&,
    CombatActorManagerIdentity&,CombatActorEffectOwner&,CombatManagerControlEvents&,CombatTargetCommandOwner&,
    CombatAttackActions&,ChapterCombatEndBorrowers&,pal4::sdl_game::ChapterCombatConsoleQueue&,
    pal4::graphics::LibrwCombatScreenCatalog&,CombatStartInputCallbackProvider&,ICombatSystemStartRenderRuntime&,
    ChapterCombatUi&,PlayerRoster&,PlayerEquipment&,CombatSkillSystemOwner&,std::uint32_t,ChapterCombatRosterRetirement&);
std::uint32_t DriveOriginalCombatBattle(const std::filesystem::path&,CombatStartOwner&,
    ChapterCombatSystemOwner&,CombatActorStateQueries&,CombatJointEventOwner&,CombatSkillExecution&,
    CombatSkillSystemOwner&,CombatAttackActions&,CombatCommandSelection&,CombatTargetCommandOwner&,
    CombatPhysicalServices&,CombatFendOffServices&,EffectPlayback&,ChapterCombatStatsActors&,
    CombatActorActionEvents&,NativeScriptEventRouter&,RandomNumberGenerator&,CombatActorStartMotion&,
    CombatDeathStateReset&,const CombatFormulaCatalog&,const std::function<void()>&,
    CombatPlayerStateEvents&,CombatMonsterStateEvents&,ICombatNormalAttackActorServices&,
    ICombatReactionTasks&,CombatActorEffectOwner&,CombatDeadTaskDomain&,float&,CombatActorFrameRuntime*,
    ICombatDeathExitServices&,ChapterCombatGameStats&);
void TestCombatActorVisualsGpu(ChapterCombatSystemOwner&,CombatStartOwner&,ChapterCombatStatsActors&,
    CombatMonsterStateEvents&,NativeScriptEventRouter&,CombatCameraProvider&,RenderDevice&,
    ChapterCombatActorVisualEvents&,const std::filesystem::path&);
void TestCombatShadowInventory(CombatStartOwner&,ArenaSource&);
void TestCombatActorAlphaQueueGpu(RenderBackend&,CombatCameraProvider&,const CombatBoundModelView&,const std::filesystem::path&);
void TestProductionCombatBattle(const std::filesystem::path&,CombatStartOwner&,ChapterCombatSystemOwner&,
    CombatActorStartFactory&,CombatSkillSystemOwner&,RandomNumberGenerator&,NativeScriptEventRouter&,
    const OriginalCombatData&,const CombatFormulaCatalog&,EffectPlayback&,SoundServices&,CombatActorEffectOwner&,
    CombatActorManagerIdentity&,pal4::graphics::LibrwCombatScreenCatalog&,CombatEndOriginalGraphics&,
    CombatStartOriginalInput&,CombatStartOriginalPrepare&,PlayerRoster&,PlayerEquipment&,CombatPlayerStateEvents&,ChapterCombatGameStats&,
    const OriginalDatabaseCatalogs&,std::span<const UpgradeRecord>,GameDataEntries&,Inventory&,
    ChapterCombatRosterRetirement&,ICombatDeathExitServices&,pal4::NativeDialogSettingsSnapshot&);
#endif
namespace {
struct MotionFields final:ICombatStatsMotionFields {
    CombatActorStateQueries& queries;CombatSystemManagerEvents& manager;
    MotionFields(CombatActorStateQueries& q,CombatSystemManagerEvents& m):queries(q),manager(m){}
    std::uint32_t SecondaryMotionState(std::uint32_t actor)override{return queries.SecondaryState(actor);}
    std::uint32_t Metric832(std::uint32_t actor)override{return manager.TurnCount(actor);}
};
struct Selection final:ICombatAttackSelection {
    CombatActorRegistry& registry;CombatStageEntry& stage;
    Selection(CombatActorRegistry& r,CombatStageEntry& s):registry(r),stage(s){}
    std::uint32_t AttackMode(std::uint32_t actor)override{return registry.Player(actor).RoleData().words[6];}
    std::optional<std::uint32_t> FirstOpposingActor(std::uint32_t)override{if(stage.Stage().empty())return {};return stage.Stage().front();}
};
struct Visuals final:ICombatTargetVisuals {CombatJointEventOwner& events;explicit Visuals(CombatJointEventOwner& e):events(e){}void SetSelected(std::uint32_t actor,bool selected)override{(void)events.EmitUiSelect(actor,selected);}};
}
// Uses the same skill, stat-event and motion owners that entered the stage.
void TestPhysicalFromOriginalStart(CombatStartOwner& start,ChapterCombatSystemOwner& system,
    CombatActorStartFactory& factory,CombatSkillSystemOwner& skills,RandomNumberGenerator& random,
    NativeScriptEventRouter& router,const OriginalCombatData& data,const std::filesystem::path& game_data,
    EffectPlayback& effects,SoundServices& sound,CombatActorEffectOwner& actor_effects,CombatActorManagerIdentity& effect_manager,
    pal4::graphics::LibrwCombatScreenCatalog& catalog
#ifdef PAL4_COMBAT_END_HOST_TEST
    ,CombatEndOriginalGraphics& graphics,CombatStartOriginalInput& input,CombatStartOriginalPrepare& prepare,
    PlayerRoster& players,PlayerEquipment& equipment,CombatPlayerStateEvents& player_events,
    const OriginalDatabaseCatalogs& database,std::span<const UpgradeRecord> upgrades,GameDataEntries* saved_game,Inventory* saved_inventory
#endif
    ){
    if(!catalog.Initialized())throw std::logic_error("Physical fixture requires the actual Combat screen catalog");
    auto* stage=start.StageEntry();if(!stage || stage->PlayerStage().empty() || stage->Stage().empty())throw std::logic_error("Physical fixture requires real staged actors");
    auto& registry=start.Registry();auto& manager=start.ManagerEvents();auto& memory=system.Memory();
    auto formulas=CombatFormulaCatalog::ReadFromGameData(game_data);
    auto& execution=factory.Skills();auto& monster_events=factory.MonsterEvents();auto& motion=factory.Motion();
    CombatActorStateQueries states(execution);
    ChapterCombatGameStats game_stats(system,data,router);MotionFields motion_fields(states,manager);
#ifdef PAL4_COMBAT_END_HOST_TEST
    ChapterCombatRosterRetirement retirement(start,factory,actor_effects);
    std::unique_ptr<pal4::NativeDialogSettingsSnapshot> settings;
    std::unique_ptr<ChapterCombatDeathExitServices> death_services;
    if(std::getenv("PAL4_TEST_PRODUCTION_BATTLE") || std::getenv("PAL4_TEST_FULL_BATTLE")){
        if(!std::filesystem::is_regular_file(game_data.parent_path()/"pal4.set"))
            throw std::runtime_error("original pal4.set is required for Combat death processing");
        settings=std::make_unique<pal4::NativeDialogSettingsSnapshot>();
        pal4::NativeDialogSettingsFileReader reader(game_data.parent_path(),*settings);
        pal4::DialogManagerSettings::Load(settings->State(),reader);
        death_services=std::make_unique<ChapterCombatDeathExitServices>(start,execution,factory,retirement,*settings);
        if(std::getenv("PAL4_TEST_PLAYER_DEATH_REPLACEMENT")){
            const auto& entries=start.Roster().Players();
            if(entries.size()!=4u || stage->PlayerStage().size()!=3u)
                throw std::logic_error("Player death replacement test requires three staged Players and one reserve");
            const auto old=stage->PlayerStage().front();
            const auto reserve=std::find_if(entries.begin(),entries.end(),[&](const auto& entry){
                return std::find(stage->PlayerStage().begin(),stage->PlayerStage().end(),entry.actor)==stage->PlayerStage().end();
            });
            if(reserve==entries.end())throw std::logic_error("Player replacement reserve missing");
            const auto next=reserve->actor;
            const auto original=registry.Player(old).CurrentPropertyWord(82u);
            const auto different=(original+1u)%3u;
            (void)registry.Player(old).SetMirroredStageSlot(different);
            if(death_services->Slot(old)!=static_cast<std::int32_t>(different))
                throw std::logic_error("Player death slot used role identity instead of live formation");
            (void)registry.Player(old).SetMirroredStageSlot(original);
            death_services->Retire(old);
            death_services->InitializeReplacement(next,static_cast<std::int32_t>(original));
            if(stage->PlayerStage().size()!=3u || death_services->Slot(old)!=6 ||
               death_services->Slot(next)!=static_cast<std::int32_t>(original))
                throw std::logic_error("Player death replacement did not transfer the formation slot");
            death_services->Retire(next);
            death_services->InitializeReplacement(old,static_cast<std::int32_t>(original));
            if(stage->PlayerStage().size()!=3u || death_services->Slot(next)!=6 ||
               death_services->Slot(old)!=static_cast<std::int32_t>(original))
                throw std::logic_error("Player replacement could not retire and re-enter twice");
            std::cout<<"Player death replacement formation and re-entry verified\n";
        }
    }
    if(std::getenv("PAL4_TEST_PRODUCTION_BATTLE")){
        if(!saved_game || !saved_inventory)throw std::logic_error("production Combat requires restored original save owners");
        TestProductionCombatBattle(game_data,start,system,factory,skills,random,router,data,formulas,effects,sound,
            actor_effects,effect_manager,catalog,graphics,input,prepare,players,equipment,player_events,game_stats,
            database,upgrades,*saved_game,*saved_inventory,retirement,*death_services,*settings);
        return;
    }
#endif
    ChapterCombatStatsActors stats(start,system,game_stats,execution,router,motion_fields);
    CombatManagerPreviewEvents preview(system,registry,stats,effect_manager,router);
#ifdef PAL4_COMBAT_END_HOST_TEST
    pal4::CeguiSystemState coordinates;pal4::CeguiSystemInitializer::ConfigureCoordinateTransform(coordinates,800,600);
    ChapterCombatActorVisualEvents visual_events(system,start,stats,monster_events,router,graphics.Camera(),graphics.Backend().device(),
        graphics.UiSession(),[&](const auto& point){return coordinates.TransformMouseCoordinates(point);});
    visual_events.SynchronizeRoster();
    graphics.Renderer().BindActorActivities([&](std::uint32_t){visual_events.Render();});
    struct ActivityGuard {CombatSceneRender& renderer;bool active{true};~ActivityGuard(){if(active)renderer.UnbindActorActivities();}} activity_guard{graphics.Renderer()};
    auto active_camera=graphics.Camera().Activate();
    std::string camera_error;
    if(!graphics.Backend().device().setCamera(graphics.Camera().RenderPose(800.f/600.f),camera_error))
        throw std::runtime_error("Combat End camera setup: "+camera_error);
    effects.SetSceneCamera(graphics.Camera().RenderPose(800.f/600.f));
    ArenaSource shadow_source(game_data);
    TestCombatShadowInventory(start,shadow_source);
    if(const auto* output=std::getenv("PAL4_COMBAT_VISUAL_EVIDENCE"))
        TestCombatActorVisualsGpu(system,start,stats,monster_events,router,graphics.Camera(),graphics.Backend().device(),visual_events,output);
#endif
    CombatActorActionEvents actor_events(registry,router,skills,execution,manager);
    const auto source=stage->PlayerStage().front(),target=stage->Stage().front();
#ifdef PAL4_COMBAT_END_HOST_TEST
    if(const auto* output=std::getenv("PAL4_COMBAT_VISUAL_EVIDENCE"))
        TestCombatActorAlphaQueueGpu(graphics.Backend(),graphics.Camera(),registry.Monster(target).ModelBinding().View(),output);
#endif
    const auto source_state=manager.ActionState(source),target_state=manager.ActionState(target);
    if((source_state!=1u && source_state!=2u && source_state!=5u) ||
       (target_state!=1u && target_state!=2u && target_state!=5u))
        throw std::logic_error("Physical fixture actor is not ready after production startup: source="+
            std::to_string(source_state)+" target="+std::to_string(target_state));
    const auto owner=memory.Allocate(80u);struct Free{ObjectMemory& m;std::uint32_t p;~Free(){(void)m.Free(p);}} free{memory,owner};
    CombatTaskQueue combat_queue(registry,skills);
    CombatAttackActions attacks(registry,skills,actor_events,manager,system,router,owner,combat_queue);
    CombatDeathStateReset death_reset(registry,execution,skills,monster_events,
        [&](std::uint32_t actor,float alpha){
            if(registry.Kind(actor)==CombatActorKind::player)
                registry.Player(actor).Cache().CurrentSceneModel().ResetAlphaAndQueue(alpha);
            else registry.Monster(actor).ModelBinding().SceneModel().ResetAlphaAndQueue(alpha);
        });
    CombatActorDeathLifecycle death_lifecycle(registry,execution,actor_events,manager,stats,death_reset);
    CombatDeadTaskDomain deaths(system,registry,execution,actor_events,states,attacks.TaskQueue(),death_lifecycle,&effects);
    CombatJointEventOwner joint(memory,registry,router);Selection selection(registry,*stage);Visuals visuals(joint);
    CombatCommandSelection commands(memory,registry,router,selection);
    CombatTargetCommandOwner targets(memory,registry,*stage,router,commands,visuals,owner,attacks.CommandRuntime(),states);
    CombatReactionOwner reaction(registry,execution,actor_events,stats,[&](std::uint32_t id)->ActorPlayback&{return registry.Kind(id)==CombatActorKind::player?registry.Player(id).Playback():registry.Monster(id).Playback();});
    CombatMissActions reactions(system,registry,skills,execution,reaction,stats,attacks.TaskQueue());
    reactions.BindWounded(states,actor_events,sound,deaths);
    reactions.BindFinalHit(effects,actor_effects);
    CombatPrimaryStateTransition transition(registry,execution,skills,monster_events);
    CombatNormalAttackActorServices actor_services(registry,execution,states,manager,transition);
    CombatNormalAttackProbability probability(registry,formulas,skills);
    CombatNormalAttackEffects hit(registry,system,execution,probability,stats,actor_services,reactions);
    float scale=1.0f;CombatPhysicalActionServices services;
    services.refresh_motion=[&](std::uint32_t actor,std::uint32_t flags){motion.Update(actor,flags);};
    services.formation_position=[&](std::uint32_t actor){return motion.FormationPosition(actor);};
    services.react_attack=[&](std::uint32_t actor,std::uint32_t other){(void)stats.DispatchActorEvent("ae_react_attack",actor,other);};
    services.joint_respond=[&](std::uint32_t actor,std::uint32_t other){(void)joint.EmitJointRespond(actor,other);};
    CombatPhysicalServices physical(registry,*stage,system,formulas,sound,hit,execution,states,manager,effects,scale,router,[&]{return random.Next();},std::move(services));physical.Bind(attacks);
    CombatFendOffServices fend(registry,system,skills,physical,effects,scale,[&](std::uint32_t actor,std::uint32_t flags){motion.Update(actor,flags);});
    reactions.BindFendOff(states,actor_events,deaths,attacks.MessageActions(),fend);
    struct QueueGuard{CombatAttackActions& attacks;bool active{true};~QueueGuard(){if(active)attacks.Clear();}} queue_guard{attacks};
#ifdef PAL4_COMBAT_END_HOST_TEST
    std::uint32_t battle_result{};
    EffectPlayback::Handle result_effect{};
    if(std::getenv("PAL4_TEST_PLAYER_DEATH_LIFECYCLE")) {
        execution.BindActorEffects(actor_effects);
        struct SkillEffectsGuard {CombatSkillExecution& skills;CombatActorEffectOwner& effects;~SkillEffectsGuard(){skills.UnbindActorEffects(effects);}} guard{execution,actor_effects};
        execution.ProcessSkill(17057,target,target,source);
        const auto& permanent=registry.Player(source).Skills().Permanent();
        if(std::none_of(permanent.begin(),permanent.end(),[](const auto& item){return item.id==17006 && !item.tombstone;}))
            throw std::logic_error("Player death fixture requires original permanent Skill 17006");
        registry.Player(source).SetCurrentStat(7u,0);
        TestCombatPlayerDeathLifecycle(death_lifecycle,registry,manager,stats,system,router,source,target);
        std::cout<<"controlled Player death and permanent skill cleanup contract passed\n";
    } else if(std::getenv("PAL4_TEST_MUTEX_RESET")) {
        if(execution.UsesActorEffects(actor_effects))throw std::logic_error("mutex fixture effect owner was already bound");
        {
        execution.BindActorEffects(actor_effects);
        struct SkillEffectsGuard {CombatSkillExecution& skills;CombatActorEffectOwner& effects;~SkillEffectsGuard(){skills.UnbindActorEffects(effects);}} guard{execution,actor_effects};
        if(!execution.UsesActorEffects(actor_effects))throw std::logic_error("mutex fixture effect owner binding missing");
        const auto basic=pal4::NativePlayerBasicFieldSchema::Build();
        const auto water=std::find_if(basic.begin(),basic.end(),[](const auto& field){return field.name=="EASA_WATER_IMMUNITY";});
        if(water==basic.end())throw std::logic_error("mutex fixture immunity field missing");
        const auto before=registry.Player(source).ActorState();
        const auto bits=before.current.at((water->slot_offset-0x658u)/4u);
        std::cout<<"mutex fixture player="<<source<<" monster="<<target<<" role="<<registry.Player(source).RoleId()
                 <<" rng_index="<<random.Index()<<" hp="<<registry.Player(source).CurrentStat(7u)
                 <<" immunity_type="<<water->type<<" immunity_bits="<<bits<<'\n';
        const auto trace=router.Subscribe(router.Key("ae_call_fun_id"),1u,[&](std::uint32_t token){
            const auto payload=execution.ReadEventPayload(token);
            if(payload.size()==4u)std::cout<<"mutex fixture callback="<<std::bit_cast<std::int32_t>(payload[3])
                                          <<" rng_index="<<random.Index()<<'\n';
        });
        struct TraceGuard {NativeScriptEventRouter& router;std::uint32_t token;~TraceGuard(){(void)router.Unsubscribe(token);}} trace_guard{router,trace};
        execution.ProcessSkill(17057,target,target,source);
        std::cout<<"mutex fixture after hp="<<registry.Player(source).CurrentStat(7u)<<" rng_index="<<random.Index()<<" timed=";
        for(const auto& item:registry.Player(source).Skills().Timed())std::cout<<item.id<<',';
        std::cout<<" permanent=";
        for(const auto& item:registry.Player(source).Skills().Permanent())std::cout<<item.id<<',';
        std::cout<<'\n';
        ::TestOriginalCombatMutexSkill(registry,execution,skills,death_reset,monster_events,router,source);
        execution.CleanupActorSkills(source);
        }
        if(execution.UsesActorEffects(actor_effects))throw std::logic_error("mutex fixture effect owner remained bound");
        std::cout<<"original Skill 17006 mutex reset contract passed\n";
    } else if(std::getenv("PAL4_TEST_ORIGINAL_MAGIC")) {
        execution.BindActorEffects(actor_effects);
        struct MagicEffectsGuard {CombatSkillExecution& skills;CombatActorEffectOwner& effects;~MagicEffectsGuard(){skills.UnbindActorEffects(effects);}} magic_effects_guard{execution,actor_effects};
        CombatActorFrameRuntime actor_frame(registry,*stage,graphics.Renderer(),
            [&](float elapsed){visual_events.UpdatePlayers(elapsed);},
            [&](float elapsed){visual_events.UpdateMonsters(elapsed);},
            [&](float elapsed){attacks.Update(elapsed);});
        TestOriginalMagicContract(start,system,execution,skills,attacks,commands,targets,physical,effects,stats,actor_events,player_events,
            monster_events,actor_services,reactions,actor_effects,motion,deaths,formulas,data,router,scale,[&](float dt){
                effects.SetSceneCamera(graphics.Camera().RenderPose(800.f/600.f));actor_effects.SyncAttachments();physical.SyncAttachments();
                fend.SyncAttachments();effects.Advance(dt);actor_frame.Advance(dt);});
    } else if(std::getenv("PAL4_TEST_RESULT_ACTIONS")) {
        CombatActorFrameRuntime actor_frame(registry,*stage,graphics.Renderer(),
            [&](float elapsed){visual_events.UpdatePlayers(elapsed);},
            [&](float elapsed){visual_events.UpdateMonsters(elapsed);},
            [&](float elapsed){attacks.Update(elapsed);});
        result_effect=TestOriginalCombatResultActions(start,system,skills,attacks,reaction,fend,actor_events,motion,actor_effects,
            effects,router,random,[&](float dt){effects.SetSceneCamera(graphics.Camera().RenderPose(800.f/600.f));actor_effects.SyncAttachments();physical.SyncAttachments();
                fend.SyncAttachments();effects.Advance(dt);actor_frame.Advance(dt);});
    } else if(std::getenv("PAL4_TEST_FULL_BATTLE")) {
        CombatActorFrameRuntime actor_frame(registry,*stage,graphics.Renderer(),
            [&](float elapsed){visual_events.UpdatePlayers(elapsed);},
            [&](float elapsed){visual_events.UpdateMonsters(elapsed);},
            [&](float elapsed){attacks.Update(elapsed);});
        battle_result=DriveOriginalCombatBattle(game_data,start,system,states,joint,execution,skills,attacks,
            commands,targets,physical,fend,effects,stats,actor_events,router,random,motion,death_reset,formulas,
            [&]{effects.SetSceneCamera(graphics.Camera().RenderPose(800.f/600.f));actor_effects.SyncAttachments();},player_events,monster_events,actor_services,reactions,actor_effects,deaths,scale,&actor_frame,*death_services,game_stats);
    } else {
#endif
    TestOriginalMonsterTurn(game_data,system,registry,states,*stage,manager,joint,execution,skills,
        attacks,physical,fend,effects,stats,actor_events,router,random,motion,death_reset,formulas,
        [&]{actor_effects.SyncAttachments();});
    std::cout<<"Physical attack start seed="<<skills.Seed()<<" rng_index="<<random.Index()<<'\n';
    TestOriginalPhysicalFlow(registry,router,stats,actor_events,commands,targets,attacks,physical,fend,effects,[&]{actor_effects.SyncAttachments();},actor_services,random,source,target);
#ifdef PAL4_COMBAT_END_HOST_TEST
    }
    visual_events.UnsubscribeEvents();
    pal4::graphics::LibrwCombatMatFxServices matfx(graphics.Backend(),graphics.Camera(),memory,system.Token());
    ChapterCombatColdOwner cold(system,skills,router,matfx,game_data,
        [&](std::uint32_t console,std::uint32_t callback,std::uint32_t payload){
            if(console!=cold.GetConsole())throw std::invalid_argument("foreign Combat console callback");
            visual_events.DispatchConsole(callback,payload);
        });
    pal4::sdl_game::ChapterCombatConsoleQueue console(system,cold,visual_events.Activities());
    pal4::sdl_game::ChapterCombatStartConsoleServices console_services(system,cold,console,graphics.Camera(),router);
    graphics.Ui().BindConsoleEvents(console_services);
    struct ConsoleBindingGuard {ChapterCombatUi& ui;~ConsoleBindingGuard(){ui.UnbindConsoleEvents();}} console_binding{graphics.Ui()};
    cold.SubscribeConsoleEvents(cold.GetConsole());
    if(graphics.Ui().GetConsole()!=console.Console() || !cold.ConsoleSubscriptionCount())
        throw std::logic_error("Combat UI did not bind the live console subscriptions");
    bool foreign_rejected{};
    try{graphics.Ui().UnsubscribeConsoleEvents(console.Console()+1u);}catch(const std::invalid_argument&){foreign_rejected=true;}
    if(!foreign_rejected || !cold.ConsoleSubscriptionCount())throw std::logic_error("Combat UI accepted a foreign console");
    graphics.Ui().UnsubscribeConsoleEvents(console.Console());
    graphics.Ui().UnsubscribeConsoleEvents(console.Console());
    if(cold.ConsoleSubscriptionCount())throw std::logic_error("Combat UI retained console subscriptions");
    input.VerifyPointerDispatch();
    input.Provider().Close();
    input.VerifyPointerRetired();
    input.Install();
    input.VerifyPointerDispatch();
    CombatManagerControlEvents control(system,effect_manager,registry,joint,router);
    ChapterCombatEndBorrowers borrowers(reactions,deaths,reaction,preview,stats,targets);
    borrowers.BindVisualRetirement([&]{cold.UnsubscribeConsoleEvents();graphics.Renderer().UnbindActorActivities();activity_guard.active=false;visual_events.Close();});
    prepare.Close();
    VerifyOriginalCombatSystemEnd(start,system,factory,effect_manager,actor_effects,control,targets,attacks,borrowers,
        console,catalog,input.Provider(),graphics.RenderSlot(),graphics.Ui(),players,equipment,skills,battle_result,retirement);
    if(result_effect.id && (effects.Contains(result_effect) || registry.Contains(source)))
        throw std::logic_error("Combat End retained EFF17 or its actor");
    input.VerifyPointerRetired();
    queue_guard.active=false;
    std::cout<<"original M01 Physical Combat End retired actual owners and restored input\n";
#else
    attacks.Clear();queue_guard.active=false;reaction.Close();
#endif
}
}
