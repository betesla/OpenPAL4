#include "combat_end_original_graphics.h"
#include "combat_start_original_input.h"
#include "combat_start_original_prepare.h"
#include "../../app/combat/actor_visual_events.h"
#include "chapter_combat_actor_visuals.h"
#include "combat_host_services.h"
#include "combat_player_ready.h"
#include "chapter_combat_ui.h"
#include "combat_system_end.h"
#include "chapter_combat_console_visuals.h"
#include "chapter_combat_ending_session.h"
#include "../../app/combat/ending_actor_services.h"
#include "chapter_combat_hints.h"
#include "ui_frame_manager.h"
#include "chapter_ui_session.h"
#include "ui/cegui/cegui_system_initializer.h"
#include "core/combat/combat_system_start_render.h"
#include "render/librw/librw_combat_matfx.h"
#include "render/librw/librw_combat_screen_catalog.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/battle_flow.h"
#include "core/combat/battle_session.h"
#include "core/combat/cold_owner.h"
#include "core/combat/game_stats.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/timed_events.h"
#include "core/session/reward_discovery.h"
#include "core/combat/combat_ending_level_effect.h"
#include "core/combat/combat_win_actions.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/combat/combat_system_ui.h"
#include "core/combat/combat_action_end_owner.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/effects/effect_playback.h"
#include "core/resources/original_database.h"
#include "core/session/system_ui.h"
#include "core/inventory/inventory.h"
#include "core/base/random_number_generator.h"
#include <iostream>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>
namespace pal4::portable {
void TestProductionCombatBattle(const std::filesystem::path& game_data,CombatStartOwner& start,
    ChapterCombatSystemOwner& system,CombatActorStartFactory& factory,CombatSkillSystemOwner& skills,
    RandomNumberGenerator& random,NativeScriptEventRouter& router,const OriginalCombatData& data,
    const CombatFormulaCatalog& formulas,EffectPlayback& effects,SoundServices& sound,
    CombatActorEffectOwner& actor_effects,CombatActorManagerIdentity& manager,
    pal4::graphics::LibrwCombatScreenCatalog& catalog,CombatEndOriginalGraphics& graphics,
    CombatStartOriginalInput& input,CombatStartOriginalPrepare& prepare,PlayerRoster& players,
    PlayerEquipment& equipment,CombatPlayerStateEvents& player_events,ChapterCombatGameStats& game_stats,
    const OriginalDatabaseCatalogs& database,std::span<const UpgradeRecord> upgrades,GameDataEntries& saved_game,Inventory& saved_inventory,
    ChapterCombatRosterRetirement& retirement,ICombatDeathExitServices& death_services,pal4::NativeDialogSettingsSnapshot& settings){
    auto& registry=start.Registry();auto* stage=start.StageEntry();
    if(!stage || stage->PlayerStage().empty() || stage->Stage().size()!=2u)
        throw std::logic_error("production Combat fixture requires the live M01 roster");
    CombatTaskQueue queue(registry,skills);
    std::unique_ptr<ChapterCombatActorVisualEvents> visuals;
    bool activities_bound{};
    ChapterCombatBattleInputs inputs{system,game_stats,start,factory,skills,random,router,formulas,effects,sound,
        actor_effects,manager,queue,graphics.Renderer(),
        [&](float elapsed){if(!visuals)throw std::logic_error("Combat Player visuals not bound");visuals->UpdatePlayers(elapsed);},
        [&](float elapsed){if(!visuals)throw std::logic_error("Combat Monster visuals not bound");visuals->UpdateMonsters(elapsed);},
        [&]{if(activities_bound){graphics.Renderer().UnbindActorActivities();activities_bound=false;}if(visuals)visuals->Close();}};
    ChapterCombatBattleSession battle(std::move(inputs));
    pal4::CeguiSystemState coordinates;pal4::CeguiSystemInitializer::ConfigureCoordinateTransform(coordinates,800,600);
    visuals=std::make_unique<ChapterCombatActorVisualEvents>(system,start,battle.Stats(),factory.MonsterEvents(),router,
        graphics.Camera(),graphics.Backend().device(),graphics.UiSession(),
        [&](const auto& point){return coordinates.TransformMouseCoordinates(point);});
    visuals->SynchronizeRoster();
    graphics.Renderer().BindActorActivities([&](std::uint32_t){visuals->Render();});activities_bound=true;
    auto& execution=factory.Skills();execution.BindActorEffects(actor_effects);
    ChapterRewardDiscovery discovery(saved_inventory,equipment.Stock(),settings.State(),settings);
    pal4::graphics::LibrwCombatMatFxServices matfx(graphics.Backend(),graphics.Camera(),system.Memory(),system.Token());
    ChapterCombatColdOwner cold(system,skills,router,matfx,game_data,
        [&](std::uint32_t console,std::uint32_t callback,std::uint32_t payload){
            if(console!=cold.GetConsole())throw std::invalid_argument("foreign Combat console callback");
            visuals->DispatchConsole(callback,payload);});
    ChapterCombatConsoleVisuals console_visuals(graphics.Host(),graphics.UiSession(),system.Memory());
    console_visuals.BindSound(sound);
    pal4::sdl_game::ChapterCombatConsoleQueue console(system,cold,console_visuals);
    console_visuals.BindExternalQueue(system.Memory(),[&](auto item,bool owned,bool delayed){console.Add(item,owned,delayed);},
        [&]{console.Reset();},[&](float elapsed){console.Update(elapsed);},[&]{(void)console.Dispatch(0u);});
    pal4::sdl_game::ChapterCombatStartConsoleServices console_services(system,cold,console,graphics.Camera(),router);
    struct ConsoleBinding{ChapterCombatUi& ui;ChapterCombatConsoleVisuals& visuals;
        ~ConsoleBinding(){visuals.Reset();ui.UnbindMainTimer();ui.UnbindConsoleEvents();visuals.UnbindExternalQueue();}} console_binding{graphics.Ui(),console_visuals};
    graphics.Ui().BindConsoleEvents(console_services);
    graphics.Ui().BindMainTimer(graphics.Frames().Memory(),graphics.Frames().Address(),graphics.Frames().Timer());
    graphics.Frames().SetEnabled(true);
    ChapterCombatTimedEvents timers(system);
    CombatWinActions win(system,registry,skills,battle.ReactionOwner(),battle.Attacks().MessageActions(),battle.FendOff(),queue,battle.ActorEvents(),
        [&](auto actor){return factory.Motion().FormationPosition(actor);},
        [&](auto actor){registry.Player(actor).Cache().RestoreRequestedModel(router,[&]{(void)skills.SkillSystemAddress();});});
    ChapterCombatEndingActorServices actor_services(registry,execution,battle.DeathReset(),win);
    CombatEndingLevelEffect level_effect(actor_effects,[&](auto actor){return factory.Motion().ActorImage(actor);});
    ChapterCombatEndingLevelUpActions level_actions{
        [&]{console.Reset();},[&](auto actor){return win.CreateLevelUp(actor);},[&](auto task){win.Discard(task);},
        [&](auto actor,auto resource,auto hook){return level_effect.Spawn(actor,resource,hook);},
        [&](auto effect){level_effect.Reset(effect);}};
    ChapterUiFrameManager::Handler ending_activity;
    ending_activity.on_push=[&]{return graphics.Ui().TemplateVisible(ChapterCombatUi::Page::Ending)?1u:0u;};
    ending_activity.on_resume=ending_activity.on_push;ending_activity.on_update=ending_activity.on_push;
    ending_activity.contains_top=[](auto)->std::uint8_t{throw std::logic_error("Ending hit test is not used by keyboard input");};
    ending_activity.contains=ending_activity.contains_top;
    CombatManagerControlEvents control(system,manager,registry,battle.Joint(),router);
    pal4::sdl_game::ChapterCombatSystemEnd end(system,battle.Targets(),battle.Attacks(),retirement,console,
        manager,actor_effects,control,catalog,input.Provider(),graphics.RenderSlot(),battle.EndBorrowers());
    graphics.Ui().BindPlayerWriteback(start,players,equipment,skills);
    graphics.Ui().BindEndCombat([&](auto token){end.Run(token);});
    struct EndBinding{ChapterCombatUi& ui;~EndBinding(){ui.UnbindEndCombat();ui.UnbindPlayerWriteback();}} end_binding{graphics.Ui()};
    input.VerifyPointerDispatch();
    std::optional<std::uint32_t> result;unsigned commands{};bool entered_result{},finished_ending{},identity_checked{};
    const bool identity_test=std::getenv("PAL4_COMBAT_IDENTITY_REPLACEMENT_TEST")!=nullptr;
    {
        struct EffectsBinding{CombatSkillExecution& skills;CombatActorEffectOwner& effects;bool bound{true};
            void Release(){if(bound){skills.UnbindActorEffects(effects);bound=false;}}
            ~EffectsBinding(){Release();}} effects_binding{execution,actor_effects};
        ChapterCombatBattleFlowInputs flow_inputs{battle,system,start,factory,skills,player_events,actor_effects,effects,router,random,formulas,database,data,
            [](auto actor,auto source,auto,const AiActorStateLog& state){std::clog<<"AI state actor="<<actor<<" source="<<source<<" state="<<state.state<<'\n';},
            [](auto id){std::clog<<"AI missing record="<<id<<'\n';},
            [](auto actor,auto,auto branch,auto type,auto team,auto enemy){std::clog<<"AI actor="<<actor<<" type="<<unsigned(type)<<" team="<<team<<" enemy="<<enemy<<" branch="<<branch<<'\n';},
            [](auto actor,auto,auto message,auto target){std::clog<<"AI actor="<<actor<<" event="<<message<<" target="<<target<<'\n';}};
        ChapterCombatBattleFlow flow(std::move(flow_inputs));
        flow.BindDeath(death_services);
        game_stats.Subscribe();
        ChapterCombatPlayerReady player_ready(start,system,execution,factory.Motion(),battle.Joint(),router,
            [&](std::uint32_t token){if(!battle.Joint().OwnsActor(token))throw std::invalid_argument("foreign Player ready payload");return battle.Joint().DecodeActor(token);});
        ChapterCombatEndingSessionInputs ending_inputs{graphics.Ui(),graphics.Frames(),graphics.Hints(),system,game_stats,start,skills,execution,formulas,
            saved_game,saved_inventory,players,equipment,equipment.Stock().Catalog(),database,upgrades,timers,queue,sound,router,actor_services,std::move(level_actions),
            [&]{return player_ready.ReadyActor();},[&]{console_visuals.ShowVictory();},
            [&](auto child,auto& tasks,auto& window){console_visuals.ShowRank(child,tasks,window,system);},
            [&](auto set,auto image,float scale,float x,float y){console_visuals.ShowDefeat(set,image,scale,x,y);},std::move(ending_activity)};
        ChapterCombatEndingSession ending(std::move(ending_inputs));
        const auto over=router.Subscribe(router.Key("combat_over"),3u,[&](std::uint32_t payload){
            if(result)throw std::logic_error("duplicate Combat outcome");
            result=system.Memory().ReadDword(payload);});
        const auto stop=router.Subscribe(router.Key("stop_select_target"),2u,[&](std::uint32_t){player_ready.ResetControl();});
        struct Subscriptions{NativeScriptEventRouter& router;std::uint32_t over,stop;~Subscriptions(){(void)router.Unsubscribe(over);(void)router.Unsubscribe(stop);}} subscriptions{router,over,stop};
        constexpr float step=1.f/60.f;constexpr unsigned limit=36000u;
        for(unsigned frame=0;frame<limit;++frame){
            effects.SetSceneCamera(graphics.Camera().RenderPose(800.f/600.f));
            battle.SyncAttachments();effects.Advance(step);battle.AdvanceActors(step);(void)start.ManagerEvents().DispatchFrame(step);
            timers.Update(step);graphics.Frames().Advance(step);console.Update(step);ending.Tick(step);
            if(result){graphics.UiSession().advanceTime(step);graphics.UiSession().render();console_visuals.Render();}
            if(!result && player_ready.ControlStarted() && !queue.Count()){
                const auto actor=player_ready.ControlActor();if(!actor)throw std::logic_error("Player control actor absent");
                battle.Commands().DispatchAttack(actor);++commands;
                if(battle.Targets().Active()){
                    bool selected=false;for(auto target:battle.Targets().Candidates())if(battle.Targets().IsValidTarget(target)){battle.Targets().Select(target);selected=true;break;}
                    if(!selected)throw std::logic_error("Player has no valid Combat target");
                    battle.Targets().Confirm();
                    if(identity_test && !identity_checked){
                        const auto source=stage->Stage().front();unsigned ended{};
                        const auto subscription=router.Subscribe(router.Key("ae_end_action"),1u,[&](std::uint32_t event){
                            if(battle.ActorEvents().OwnsCurrentPayload(event) && battle.ActorEvents().Actor(event)==actor)++ended;
                        });
                        try{
                            if(start.ManagerEvents().ActionState(actor)!=2u || queue.Count()!=1u)
                                throw std::logic_error("Player attack was not active before identity replacement");
                            (void)battle.Reactions().RegisterWounded(actor,source);
                            if(ended!=1u || queue.Count()!=2u)
                                throw std::logic_error("Player Wounded replacement did not end the active attack");
                        }catch(...){(void)router.Unsubscribe(subscription);throw;}
                        if(!router.Unsubscribe(subscription))throw std::logic_error("identity test subscription missing");
                        identity_checked=true;std::cout<<"Player identity replacement EndAction verified\n";
                    }
                }
            }
            if(result && !entered_result && ending.ResultStep()==1u){
                if(!graphics.Frames().DispatchKey(28u))throw std::logic_error("Ending result key was not handled");
                entered_result=true;
            }
            if(auto finished=ending.TakeEndRequest()){
                if(!result || *finished!=*result || !entered_result)throw std::logic_error("Ending finished without its result input");
                ending.Close();queue.Clear();win.Close();flow.Close();effects_binding.Release();
                visuals->UnsubscribeEvents();
                prepare.Close();
                (void)pal4::CombatSystemUi::EndSequence(system.Token(),*finished,graphics.Ui());
                finished_ending=true;
                break;
            }
        }
        if(identity_test && !identity_checked)throw std::runtime_error("Player identity replacement was not exercised");
        if(!result || !entered_result || !finished_ending)throw std::runtime_error("production Combat did not finish the Ending sequence");
        std::cout<<"production Combat outcome="<<*result<<" commands="<<commands<<" rng_index="<<random.Index()<<'\n';
        flow.Close();
    }
    if(system.ReadWord(system.Token()+508u)!=7u || system.ReadByte(system.Token()+516u)!=1u ||
       start.StageEntry() || start.Registry().Size() || catalog.Initialized() || input.Installed())
        throw std::logic_error("production Combat Ending did not retire its live owners");
    input.VerifyPointerRetired();battle.Close();
}
}
