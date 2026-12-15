#include "factory.h"
#include "factory_core.h"
#include "frame_assembly.h"
#include "staged_services.h"
#include "librw_graphics.h"
#include "debug_report.h"
#include "application.h"
#include "battle_audio.h"
#include "effects.h"
#include "game_object.h"
#include "platform.h"
#include "render_hooks.h"
#include "scene_platform.h"
#include "start_managers.h"
#include "combat_system_end.h"
#include "input.h"
#include "update_platform.h"
#include "chapter_combat_ui.h"
#include "chapter_combat_console_visuals.h"
#include "live_battle.h"
#include "live_ending.h"
#include "combat_player_ready.h"
#include "core/combat/combat_target_command_owner.h"
#include "actor_visual_events.h"
#include "combat_render_callback_slot.h"
#include "core/combat/graphics_services.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include "core/combat/game_stats.h"
#include "core/scene/application_states.h"
#include "core/combat/composition.h"
#include "core/combat/combat_runtime_owner.h"
#include "core/session/state_registry.h"
#include "core/combat/end_services.h"
#include "core/combat/scheduling.h"
#include "core/combat/system_owner.h"
#include "core/combat/timed_events.h"
#include "core/session/game_session.h"
#include "core/combat/model_lifecycle.h"
#include "core/combat/render_platform.h"
#include "core/scene/world_frame_context.h"
#include "core/scene/world_frame_runtime.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/battle_session.h"
#include "media/audio/effect_audio.h"
#include "core/effects/effect_group_renderer.h"
#include "media/audio/openal_combat_listener.h"
#include "core/effects/effect_texture.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "core/combat/cold_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_player_equipment.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_task_queue.h"
#include "core/resources/original_database.h"
#include "core/combat/combat_start_owner.h"
#include <bit>
#include <stdexcept>
#include <fstream>
#include <utility>

namespace pal4::sdl_game {
struct ChapterCombatFactory::Impl : ChapterCombatFactoryCore {
    Ui& ui;Media& media;
    std::unique_ptr<portable::IChapterCombatGraphicsServices> graphics;
    static constexpr std::uint32_t arena_token=1u,camera_token=2u,router_token=3u;
    portable::Matrix frame_matrix{};
    std::unique_ptr<ChapterCombatUi> combat_ui;
    std::unique_ptr<ChapterCombatConsoleVisuals> console_visuals;
    std::unique_ptr<ChapterCombatUpdatePlatform> update;
    std::unique_ptr<ChapterCombatUiFrameManager> frame_adapter;
    std::unique_ptr<ChapterCombatScenePlatform> scene;
    std::unique_ptr<portable::ICombatScreenCatalog> catalog;
    std::unique_ptr<ChapterCombatGameObject> game_object;
    std::unique_ptr<ChapterCombatStartManagers> managers;
    std::unique_ptr<portable::ICombatMatFxSessionServices> matfx;
    std::unique_ptr<portable::ChapterCombatColdOwner> cold;
    std::unique_ptr<ChapterCombatRenderHooksOwner> render_hooks;
    std::unique_ptr<ChapterCombatFrameAssembly> frame;
    std::unique_ptr<portable::CombatManagerControlEvents> control;
    std::unique_ptr<ChapterCombatSystemEnd> end;
    std::unique_ptr<ChapterCombatLiveEnding> ending;
    std::unique_ptr<portable::ChapterCombatEndServices> scene_result;
    bool quick_bound{},end_bound{},runtime_faulted{},seed_reported{};
    ChapterCombatEffects* effects{};
    ChapterCombatApplication* application{};
    Impl(portable::ChapterHost& h,Ui& u,Media& m,portable::RenderBackend& b,SDL_Window* w,
         std::unique_ptr<portable::IChapterCombatGraphicsServices> g,std::optional<std::uint32_t> seed)
        :ChapterCombatFactoryCore(h,b,w,seed),ui(u),media(m),graphics(std::move(g)){
        std::string missing;
        const auto require=[&](bool present,const char* name){if(!present){if(!missing.empty())missing+=", ";missing+=name;}};
        require(window!=nullptr,"SDL window");require(bool(graphics),"combat graphics services");require(bool(host.game_camera),"game camera");
        require(bool(host.application_states),"application states");require(bool(host.combat_scripts),"combat scripts");
        require(host.global_game!=nullptr,"global game");require(host.global_settings!=nullptr,"global settings");
        require(host.global_snapshot!=nullptr,"global snapshot");require(bool(host.player_equipment),"player equipment");
        require(bool(host.sound_services),"sound services");
        if(!missing.empty())throw std::logic_error("Combat factory missing Chapter owners: "+missing);
    }
    void ReportSeed(){
        if(!seed_reported && skills.IsConstructed()){
            host.trace<<"combat skill seed="<<skills.Seed()<<" first_observed_rng_index="<<random.Index()<<std::endl;
            seed_reported=true;
        }
    }
    void ReleaseBorrowers(){
        ending.reset();
        scene_result.reset();
        if(render_hooks)render_hooks->ReleaseBattle();
        end.reset();control.reset();effects=nullptr;
        frame.reset();render_hooks.reset();
        cold.reset();matfx.reset();managers.reset();game_object.reset();catalog.reset();
        scene.reset();frame_adapter.reset();update.reset();console_visuals.reset();combat_ui.reset();
    }
    ~Impl(){
        if(application)std::terminate();
        ReleaseBorrowers();
    }
};
ChapterCombatFactory::ChapterCombatFactory(portable::ChapterHost& host,Ui& ui,Media& media,
    portable::RenderBackend& backend,SDL_Window* window,std::optional<std::uint32_t> seed)
    :ChapterCombatFactory(host,ui,media,backend,window,CreateLibrwCombatGraphicsServices(backend),seed){}
ChapterCombatFactory::ChapterCombatFactory(portable::ChapterHost& host,Ui& ui,Media& media,
    portable::RenderBackend& backend,SDL_Window* window,std::unique_ptr<portable::IChapterCombatGraphicsServices> graphics,std::optional<std::uint32_t> seed)
    :impl_(std::make_unique<Impl>(host,ui,media,backend,window,std::move(graphics),seed)){}
ChapterCombatFactory::~ChapterCombatFactory()=default;
std::unique_ptr<ChapterCombatApplication> ChapterCombatFactory::Create(ChapterUiSession& session,ChapterUiFrameManager* shared_frames){
    auto& p=*impl_;
    if(p.application || !p.host.application_states || p.host.application_states->IsShutdown() ||
       !p.host.effect_system_registry || !p.host.global_game || !p.host.global_settings)
        throw std::logic_error("Combat factory is not ready for a new application");
    struct Rollback {
        Impl& owner;bool active{true};
        ~Rollback(){if(active)owner.ReleaseBorrowers();}
    } rollback{p};
    p.combat_ui=std::make_unique<ChapterCombatUi>(session,p.system,p.router);p.combat_ui->Stage();
    p.console_visuals=std::make_unique<ChapterCombatConsoleVisuals>(p.host,session,p.system.Memory());
    p.scene_result=std::make_unique<portable::ChapterCombatEndServices>(p.host,p.system);
    auto make=[&p,&session](ChapterCombatEffects& effects,ChapterCombatAudio& audio,
                                 ChapterUiFrameManager& frames,ChapterCombatApplication::InputFactory input){
        p.effects=&effects;
        p.update=std::make_unique<ChapterCombatUpdatePlatform>(p.host,*p.host.application_states,p.system,p.ui,session,frames);
        p.frame_adapter=std::make_unique<ChapterCombatUiFrameManager>(frames);
        p.scene=std::make_unique<ChapterCombatScenePlatform>(p.host,p.ui,p.host.application_states->CombatComposition().Requests(),
            p.system,*p.host.global_game,*p.host.global_settings,p.camera,*p.frame_adapter,*p.combat_ui);
        p.catalog=p.graphics->CreateScreenCatalog(p.system,effects.Manager());
        if(!p.catalog)throw std::logic_error("Combat graphics backend did not create a screen catalog");
        p.game_object=std::make_unique<ChapterCombatGameObject>(p.system,effects.Manager(),*p.host.effect_system_registry,
            p.camera,*p.catalog,*p.host.application_states,p.geometry);
        p.managers=std::make_unique<ChapterCombatStartManagers>(p.system,effects.Manager(),*p.game_object);
        p.matfx=p.graphics->CreateMatFx(p.camera,p.system.Memory(),p.system.Token());
        if(!p.matfx)throw std::logic_error("Combat graphics backend did not create MatFX services");
        p.cold=std::make_unique<portable::ChapterCombatColdOwner>(p.system,p.skills,p.router,*p.matfx,p.host.game_data,
            [&p](std::uint32_t console,std::uint32_t callback,std::uint32_t payload){
                if(!p.application || console!=p.cold->GetConsole())
                    throw std::logic_error("Combat console visual owner is not bound");
                p.application->Platform().DispatchConsoleVisual(callback,payload);
            });
        p.render_hooks=std::make_unique<ChapterCombatRenderHooksOwner>(p.system,p.backend,p.camera,effects,p.geometry,
            CombatRenderUiServices{*p.combat_ui,[&p]{p.update->RenderUi();},
                [&p]{return p.console_visuals->ExternalQueueBound();},[&p]{p.console_visuals->Render();}},p.random,p.router);
        p.frame=std::make_unique<ChapterCombatFrameAssembly>(p.host,p.system,p.backend,p.camera,effects.Playback(),
            *p.render_hooks,p.update->SceneUpdateHost(),*p.catalog,p.arena_token,p.camera_token,p.frame_matrix);
        return ChapterCombatPlatformInputs{p.host,*p.host.application_states,p.system,p.frame->Render(),*p.render_hooks,*p.scene,
            CreateSdlCombatUiServices(p.ui,*p.combat_ui,*p.frame_adapter,*p.scene),
            *p.frame_adapter,*p.cold,p.camera,*p.combat_ui,*p.managers,p.timers,p.stats,p.database,p.player_events,p.combat,
            p.host.player_equipment->Stock(),p.activation,p.frame->Models(),p.hands,p.router,p.scheduling,p.skills,effects.Playback(),
            std::move(input),audio.Listener(),effects.Prepare(),effects.Manager(),p.formulas,p.random,effects.Manager().Token(),
            p.router_token,p.arena_token,p.camera_token,
            [](ChapterCombatStagedContext context){return CreateSdlCombatStagedServices(context);}};
    };
    auto result=std::make_unique<ChapterCombatApplication>(*p.host.application_states,*p.host.combat_scripts,p.system,p.backend,
        p.callback_slot,p.window,p.router,[&host=p.host](std::string_view path){return host.ReadSound(path);},
        p.host.context_generation,portable::OpenAlDistanceModel::inverse_clamped,
        [&p](auto name){return portable::ReadEffectPlan(*p.documents.Load(name));},p.textures,p.host.crt_random,
        p.host.particle_counts,p.host.effect_preview_counts,p.host.effect_range_random,p.effect_audio,p.media,nullptr,std::move(make),
        [&p]{p.ReleaseBorrowers();},shared_frames);
    rollback.active=false;
    p.application=result.get();p.render_hooks->BindPlatform(result->Platform());p.render_hooks->BindInput(result->Input());
    result->Platform().BindStagedConsumers([&p](ChapterCombatLiveBattle& live){
        auto& platform=p.application->Platform();auto& battle=live.Battle();
        try{
            p.render_hooks->BindQuickEnd(live.QuickEnd());p.quick_bound=true;
            p.control=std::make_unique<portable::CombatManagerControlEvents>(p.system,p.effects->Manager(),
                platform.Start().Registry(),battle.Joint(),p.router);
            p.end=std::make_unique<ChapterCombatSystemEnd>(p.system,battle.Targets(),battle.Attacks(),live.Retirement(),
                platform.ConsoleAnimations(),[&battle]{battle.EndBorrowers().Retire();},
                [&p,&platform](std::uint32_t object){
                    if(object!=p.effects->Manager().Token())throw std::invalid_argument("foreign Combat game object");
                    p.game_object->Deinitialize();platform.ActorEffects().ClearOwnedEffects();p.control->Close();
                },[&p](std::uint32_t callback){
                    p.application->Input().Provider().Close();
                    if(p.callback_slot.GetRenderCallback()!=callback)throw std::logic_error("Combat callback restoration differs");
                });
            p.render_hooks->BindEnd(*p.end);p.end_bound=true;
            p.ending=std::make_unique<ChapterCombatLiveEnding>(ChapterCombatLiveEndingInputs{
                p.host,*p.combat_ui,*p.console_visuals,platform,live,*p.end,p.system,p.stats,p.skills,p.formulas,p.database,p.router,*p.render_hooks});
        }catch(...){
            p.ending.reset();if(p.end_bound){p.render_hooks->UnbindEnd(*p.end);p.end_bound=false;}
            p.end.reset();p.control.reset();if(p.quick_bound){p.render_hooks->UnbindQuickEnd(live.QuickEnd());p.quick_bound=false;}throw;
        }
    },[&p]{
        p.ending.reset();if(p.end_bound){p.render_hooks->UnbindEnd(*p.end);p.end_bound=false;}
        p.end.reset();p.control.reset();
        if(p.quick_bound){p.render_hooks->UnbindQuickEnd(p.application->Platform().LiveBattle()->QuickEnd());p.quick_bound=false;}
    },[&p]{
        p.game_object->Deinitialize();
        p.application->Platform().ActorEffects().ClearOwnedEffects();
    });
    return result;
}
void ChapterCombatFactory::Tick(float elapsed,const std::function<void(std::uint32_t)>& observe_end){
    auto& p=*impl_;p.ReportSeed();if(!p.ending)return;
    try { p.ending->Tick(elapsed); }
    catch(...) { p.runtime_faulted=true; throw; }
    if(p.ending->Finished()){
        if(observe_end)observe_end(p.system.Frame().result);
        p.quick_bound=p.end_bound=false;p.ending.reset();p.end.reset();p.control.reset();
        p.host.application_states->CompleteCombatFrame();
        if(p.update->TakeGameOverRequest())
            p.host.application_states->TransitionCombatToGameOver();
    }
}
CombatInputObservation ChapterCombatFactory::ObserveInput() const{
    auto& p=*impl_;CombatInputObservation result;
    p.ReportSeed();
    if(p.skills.IsConstructed())result.combat_seed=p.skills.Seed();
    if(!p.application)return result;
    result.available=true;result.system_phase=p.system.Frame().phase;result.system_result=p.system.Frame().result;
    const auto config=p.system.Snapshot();result.configured_turn=config.words[0];result.configured_monster=config.words[1];result.configured_result=config.words[4];
    if(p.ending)result.result_step=p.ending->ResultStep();
    if(auto* live=p.application->Platform().LiveBattle()){
        auto& ready=live->PlayerReady();result.control_started=ready.ControlStarted();result.control_actor=ready.ControlActor();
        auto& target=live->Battle().Targets();result.target_active=target.Active();result.target=target.CurrentTarget();
        result.target_valid=result.target_active && result.target && target.IsValidTarget(result.target);
        auto& roster=p.application->Platform().Start().Roster();
        auto& manager=p.application->Platform().Start().ManagerEvents();
        for(const auto& task:live->Battle().Attacks().TaskQueue().Observe())
            result.tasks.push_back({task.task,task.actor,task.ready,task.enabled});
        for(const auto& entry:roster.Players()){
            const auto& model=*entry.model;
            CombatActorObservation actor;
            actor.actor=entry.actor;actor.record_id=model.RoleId();actor.player=true;
            actor.facet_state=model.FacetState();actor.turn_count=model.TurnCount();
            if(manager.HasActor(actor.actor))actor.action_progress=manager.Progress(actor.actor);
            actor.hp=model.CurrentStat(7);actor.rage=model.CurrentStat(8);actor.mp=model.CurrentStat(9);
            actor.health_state=static_cast<std::int32_t>(model.ActorState().current[77]);
            for(std::uint32_t i=0;i<actor.stats.size();++i)actor.stats[i]=model.Stat(i);
            for(std::uint32_t i=0;i<actor.attack_bonus.size();++i)
                actor.attack_bonus[i]=std::bit_cast<std::int32_t>(model.CurrentPropertyWord(13u+i));
            actor.equipment=model.Equipment();
            for(std::size_t i=0;i<actor.equipment.size();++i)
                for(const auto& item:model.EquipmentInstances())
                    if(item.sequence==actor.equipment[i]){actor.equipment_definitions[i]=item.definition;break;}
            result.actors.push_back(actor);
        }
        for(std::size_t n=0;n<roster.Monsters().size();++n){
            const auto& model=*roster.Monsters()[n];
            CombatActorObservation actor;
            actor.actor=roster.MonsterActor(n);actor.record_id=static_cast<std::uint32_t>(model.Id());
            actor.facet_state=model.FacetState();actor.turn_count=model.TurnCount();
            if(manager.HasActor(actor.actor))actor.action_progress=manager.Progress(actor.actor);
            actor.hp=model.CurrentStat(7);actor.rage=model.CurrentStat(8);actor.mp=model.CurrentStat(9);
            actor.health_state=model.HealthState();
            for(std::uint32_t i=0;i<actor.stats.size();++i)
                actor.stats[i]=std::bit_cast<std::int32_t>(model.CurrentPropertyWord(1u+i));
            for(std::uint32_t i=0;i<actor.attack_bonus.size();++i)
                actor.attack_bonus[i]=std::bit_cast<std::int32_t>(model.CurrentPropertyWord(13u+i));
            result.actors.push_back(actor);
        }
    }
    return result;
}
void ChapterCombatFactory::WriteDebugReport(std::ostream& out) const{
    auto& p=*impl_;
    auto* world=p.application && p.application->Platform().LiveBattle()
        ?p.application->Platform().Start().WorldScene():nullptr;
    WriteCombatDebugReport(out,ObserveInput(),world);
}
void ChapterCombatFactory::Retire(ChapterCombatApplication& application){
    auto& p=*impl_;if(p.application!=&application)throw std::logic_error("foreign Combat application retirement");
    auto& composition=p.host.application_states->CombatComposition();
    const auto state=composition.States().CurrentStateId();
    const bool interrupted=state && *state==3u &&
        (composition.Combat().WorldLoaded() || application.Platform().LiveBattle());
    if(interrupted || p.runtime_faulted || composition.States().Faulted())
        application.Platform().CleanupInterruptedBattle();
    p.host.application_states->LeaveCombatForShutdown();
    p.scene_result.reset();
    if(!p.host.application_states->IsShutdown())p.host.application_states->Shutdown();
    application.Platform().UnbindStagedConsumers();application.ClosePlatform();p.ReleaseBorrowers();application.Close();p.application=nullptr;
}
}
