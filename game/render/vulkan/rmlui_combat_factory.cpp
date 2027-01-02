#include "rmlui_combat_factory.h"
#include "../../ui/rmlui/rmlui_combat_selectors.h"
#include "rmlui_scene_damage_feedback.h"

#include "sdl_player_platform.h"
#include "vulkan_combat_graphics.h"
#include "vulkan_combat_staged_factory.h"
#include "../../app/combat/application.h"
#include "../../app/combat/battle_audio.h"
#include "../../app/sdl/jump_audio.h"
#include "../../app/combat/factory_core.h"
#include "../../app/combat/frame_assembly.h"
#include "../../app/combat/game_object.h"
#include "../../core/session/combat_host_services.h"
#include "../../app/combat/input.h"
#include "../../app/combat/combat_pointer_bounds.h"
#include "../../app/combat/combat_pointer_target.h"
#include "../../app/combat/debug_report.h"
#include "../../app/combat/live_battle.h"
#include "../../app/combat/render_hooks.h"
#include "../../app/combat/start_managers.h"
#include "../../app/combat/staged_services.h"
#include "../../core/session/combat_system_end.h"
#include "../../app/sdl/ui_input_services.h"
#include "../../app/sdl/pointer_viewport.h"
#include "../../app/combat/portable_combat_application.h"
#include "../../ui/rmlui/rmlui_combat_action_factory.h"
#include "../../ui/rmlui/rmlui_combat_activities.h"
#include "../../ui/rmlui/rmlui_combat_choice.h"
#include "../../ui/rmlui/rmlui_combat_hints.h"
#include "../../ui/rmlui/rmlui_combat_live_ending.h"
#include "../../ui/rmlui/rmlui_combat_runtime_slot.h"
#include "../../ui/rmlui/rmlui_combat_ui_services.h"
#include "../../ui/rmlui/rmlui_combat_update_platform.h"
#include "../../ui/rmlui/rmlui_player_views.h"
#include "../../ui/session/combat_role_click.h"
#include "../../core/session/combat_player_ready.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/scene/application_states.h"
#include "core/scene/scene_player_equipment_refresh.h"
#include "core/scene/scene_player_skill_execution.h"
#include "core/combat/battle_session.h"
#include "core/combat/cold_owner.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/end_services.h"
#include "core/combat/graphics_services.h"
#include "core/combat/model_lifecycle.h"
#include "core/session/game_session.h"
#include "core/session/damage_feedback.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/mods/combat_hud.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_writeback.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_runtime_owner.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/session/android_party_debug.h"
#include "core/inventory/equipment_inventory.h"
#include "media/audio/openal_combat_listener.h"
#include "media/audio/sound.h"
#include "ui/game/ui_sound_event.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
using namespace pal4::sdl_game;
namespace {
using Page=RmlCombatPages::Page;
constexpr std::uint32_t arenaToken=1u,cameraToken=2u,routerToken=3u,mainConsoleToken=0x1000u;
}
struct RmlCombatFactory::Impl {
    portable::ChapterHost& host;
    RmlChapterUi& ui;
    Media& media;
    SdlPlayerPlatform& vulkan;
    SDL_Window* window;
    std::string assets;
    portable::UiReader reader;
    std::shared_ptr<ChapterCombatSkillContext> skillContext;
    bool targetPointerPressed{};

    struct Encounter : ChapterCombatFactoryCore {
        Impl& factory;
        portable::Matrix frameMatrix{};
        ChapterSdlUiInputServices inputServices;
        RmlCombatActivities activities;
        RmlCombatRuntimeSlot runtime;
        RmlCombatPages pages;
        RmlCombatSelectors selectors;
        std::shared_ptr<portable::ControlPageView> quickView;
        RmlCombatHints hints;
        RmlCombatChoice choice;
        std::unique_ptr<portable::ChapterCombatEndServices> sceneResult;
        std::unique_ptr<portable::IChapterCombatGraphicsServices> graphics;
        std::unique_ptr<RmlCombatUpdatePlatform> update;
        std::unique_ptr<ChapterCombatScenePlatform> scene;
        std::unique_ptr<portable::ICombatScreenCatalog> catalog;
        std::unique_ptr<ChapterCombatGameObject> gameObject;
        std::unique_ptr<ChapterCombatStartManagers> managers;
        std::unique_ptr<portable::ICombatMatFxSessionServices> matfx;
        std::unique_ptr<portable::ChapterCombatColdOwner> cold;
        std::unique_ptr<ChapterCombatRenderHooksOwner> hooks;
        std::unique_ptr<ChapterCombatFrameAssembly> frame;
        std::unique_ptr<portable::CombatManagerControlEvents> control;
        std::unique_ptr<ChapterCombatSystemEnd> end;
        std::unique_ptr<RmlCombatLiveEnding> ending;
        std::unique_ptr<ChapterJumpAudioBinding> jumpAudioBinding;
        ChapterCombatApplication* application{};
        ChapterCombatEffects* effects{};
        ICombatSystemStartConsoleRuntime* console{};
        portable::CombatStartOwner* writebackStart{};
        bool inputBound{},hintsBound{},quickBound{},endBound{},faulted{},seedReported{},endingRequested{};
        struct Shape {
            std::uint32_t id{};
            const portable::Actor* asset{};
            std::optional<portable::ActorLocalBox> box;
            std::optional<std::array<float,4>> sphere;
        };
        // Vertex reduction is per model attachment, never per paused frame.
        std::array<Shape,12> hudBounds{};
        // Share cached geometry between the hint and frequent mouse motion.
        std::array<Shape,12> contactBounds{};
        unsigned nextContact{};
        const Shape& ContactBounds(std::uint32_t id,const portable::Actor& actor){
            for(const auto& shape:contactBounds)
                if(shape.id==id && shape.asset==&actor)return shape;
            auto& shape=contactBounds[nextContact++ % contactBounds.size()];
            shape={id,&actor,ActorBindBox(actor),ActorBindSphere(actor)};
            return shape;
        }
        std::optional<std::array<float,3>> ProjectMonster(std::uint32_t id,int w,int h){
            if(!application)return {};
            auto& platform=application->Platform();
            auto& renderer=platform.SceneRenderer();
            auto& actors=platform.Start().Registry();
            if(!actors.Contains(id) || actors.Kind(id)!=portable::CombatActorKind::monster ||
               !renderer.HasActiveActor(id))return {};
            auto camera=renderer.OverlayCamera();
            if(!camera)camera=backend.device().observedCamera();
            if(!camera)return {};
            auto& model=actors.Monster(id).ModelBinding().SceneModel();
            const auto view=model.View();
            const auto& hintShape=ContactBounds(id,view.actor);
            auto point=view.position;
            const auto scale=model.Scale();
            if(hintShape.box)point[1]+=(hintShape.box->minimum[1]+hintShape.box->maximum[1])*.5f*scale[1];
            const auto center=ProjectCombatContact(*camera,point,w,h);
            if(!center || (*center)[0]<0 || (*center)[0]>w || (*center)[1]<0 || (*center)[1]>h)return {};
            float radius=0;
            if(hintShape.sphere){
                const float extent=(*hintShape.sphere)[3]*std::max(std::abs(scale[0]),std::abs(scale[2]));
                for(int i=0;i<3;++i)point[i]+=extent*camera->right[i];
                if(auto edge=ProjectCombatContact(*camera,point,w,h))radius=std::abs((*edge)[0]-(*center)[0]);
            }
            return std::array{(*center)[0],(*center)[1],radius};
        }
        bool hudHint{};

        static portable::ChapterHost& RequireHost(Impl& p) {
            auto& h=p.host;
            if(
#ifndef __SWITCH__
               !p.window ||
#endif
               !p.reader || p.assets.empty() || !h.application_states || h.application_states->IsShutdown() ||
               !h.combat_scripts || !h.game || !h.arena || !h.game_camera || !h.global_game ||
               !h.global_settings || !h.global_snapshot || !h.effect_system_registry || !h.player_equipment ||
               !h.sound_services || !h.tutorial || !h.inventory)
                throw std::logic_error("Rml Combat requires a live Chapter scene and its graphics, script and UI owners");
            return h;
        }

        explicit Encounter(Impl& owner)
            :ChapterCombatFactoryCore(RequireHost(owner),owner.vulkan.Backend(),owner.window,
                std::nullopt,true,owner.skillContext),factory(owner),
             inputServices(*host.application_states,owner.media),activities(inputServices),
             pages(owner.vulkan.UiContext(),owner.assets,owner.reader),
             selectors(owner.vulkan.UiContext(),owner.assets,owner.reader,pages,database,combat,*host.inventory),
             quickView(rmlui::CreateControlPageView(owner.vulkan.UiContext(),owner.assets,owner.reader,
                 "quickCombat",{},rmlui::RootSizing::source_maximum)),
             hints(activities.Manager(),[&owner](unsigned slot){
                 return rmlui::CreateControlPageView(owner.vulkan.UiContext(),owner.assets,owner.reader,
                     slot==1u?"Combathint2Window":"CombathintWindow");
             }),
             choice(owner.vulkan.UiContext(),owner.assets,owner.reader,
                 [&owner](bool value){owner.ui.SuppressScenarioDialog(value);}),
             sceneResult(std::make_unique<portable::ChapterCombatEndServices>(host,system)),
             graphics(CreateVulkanCombatGraphicsServices(owner.vulkan.NativeHost(),backend,host.game_data)) {
            pages.BindMonsterProjection([this](auto id,int w,int h){return ProjectMonster(id,w,h);});
            pages.BindFeedback([&owner](SoundEvent event){
                if(owner.host.sound_services)try{(void)owner.host.sound_services->PlayNamedSound(DefaultUiSoundFile(event),1);}catch(const portable::OriginalSoundNotFound&){}
            });
        }
        ~Encounter(){if(application)std::terminate();}
        void ReportSeed(){
            if(!seedReported && skills.IsConstructed()){
                host.trace<<"combat skill seed="<<skills.Seed()<<" first_observed_rng_index="<<random.Index()<<std::endl;
                seedReported=true;
            }
        }
        std::array<bool,4> PageVisibility(){
            std::array<bool,4> result{};
            for(unsigned i=0;i<result.size();++i)result[i]=pages.View(static_cast<Page>(i)).Presented();
            return result;
        }
        std::unique_ptr<IChapterCombatUiServices> MakeUi(){
            RmlCombatUiBindings bindings;
            bindings.bindInput=[this]{
                factory.ui.RequireCombatUi();
                if(std::exchange(inputBound,true))throw std::logic_error("Rml Combat input already enabled");
            };
            bindings.unbindInput=[this]{factory.ui.CombatPointerCancel();inputBound=false;};
            bindings.bindConsole=[this](auto& value){
                if(console || !value.GetConsole())throw std::logic_error("Rml Combat console binding unavailable");
                console=&value;
            };
            bindings.unbindConsole=[this]{console=nullptr;};
            bindings.bindHints=[this]{
                if(hintsBound)throw std::logic_error("Rml Combat hints already bound");
                (void)hints.Ensure(1u);(void)hints.Ensure(2u);hintsBound=true;
            };
            bindings.unbindHints=[this]{
                if(hintsBound){hints.Cleanup(hints.Ensure(1u));hints.Cleanup(hints.Ensure(2u));hintsBound=false;}
            };
            bindings.bindPlayerWriteback=[this](auto& start,auto& party,auto& equipment,auto& skill){
                if(writebackStart || &party!=&host.players || &equipment!=host.player_equipment.get() ||
                   &skill!=&skills || !start.OwnsPlayers(party))
                    throw std::logic_error("Rml Combat player writeback owner mismatch");
                writebackStart=&start;
            };
            bindings.unbindPlayerWriteback=[this]{writebackStart=nullptr;};
            bindings.closePages=[this]{scene->CloseCombatUi();};
            bindings.pageVisibility=[this]{return PageVisibility();};
            bindings.ensureHint=[this](auto variant){return hints.Ensure(variant);};
            bindings.cleanupHint=[this](auto hint){hints.Cleanup(hint);};
            bindings.showHint=[this](auto id,auto text,float x,float y,float seconds,std::uint8_t flag){
                hints.Show(id,text,x,y,seconds,flag);
            };
            return std::make_unique<RmlCombatUiServices>(runtime,activities,activities.Manager(),std::move(bindings));
        }
        std::unique_ptr<RmlCombatSession> MakeSession(ChapterCombatStagedContext context,
            std::function<ChapterCombatLiveBattle*()> live) {
            RmlCombatSessionServices services;
            services.quickView=quickView;
            const auto endingPage=static_cast<unsigned>(Page::ending);
            services.pages[endingPage]=[this](const auto& event){if(ending)(void)ending->Pointer(event);};
            services.visibility=[this](Page page,bool visible,std::uint32_t parent){
                if(page!=Page::ending || parent)throw std::logic_error("unknown Rml Combat page operation");
                endingRequested=visible;
                if(ending){ending->SetVisible(visible);return;}
                if(!visible){pages.SetVisible(Page::ending,false);return;}
                // CombatSystemUi::Show initializes/clears Ending before any battle exists.
                // Actual prize display runs after the staged Ending owner has bound.
                if(application && application->Platform().LiveBattle())
                    throw std::logic_error("Rml Combat Ending owner is not published");
            };
            services.inputActive=[this]{
                return inputBound && activities.Manager().Enabled() && host.application_states->CurrentStateId()==3u &&
                    !factory.ui.TutorialVisible() && !choice.Visible();
            };
            services.choiceVisible=[this]{return choice.Visible();};
            services.key=[this](auto key){return choice.Key(key) || (ending && ending->Key(key));};
            services.selector_key=[this](auto key){return selectors.Key(key);};
            services.close_selector=[this]{selectors.Close();};
            services.open_selector=[this,live,&start=context.start](std::string_view control,std::uint32_t actor) {
                auto* battle=live();
                return battle && selectors.Open(control,actor,start.Registry(),battle->Battle());
            };
            services.enable_command=[this,&actors=context.actors,&start=context.start](std::string_view control,std::uint32_t actor) {
                constexpr std::array<std::string_view,6> controls{
                    "BtnAttack","BtnDefend","BtnStunt","BtnMagic","BtnArticle","BtnFlee"};
                const auto command=std::find(controls.begin(),controls.end(),control);
                if(command==controls.end() || system.ReadByte(system.Token()+516u)!=0u ||
                   actors.Skills().Property(actor).CommandAvailability(static_cast<unsigned>(command-controls.begin()))==0u)
                    return false;
                if(control!="BtnMagic")return true;
                const auto& players=start.Roster().Players();
                return std::any_of(players.begin(),players.end(),[](const auto& entry) {
                    const auto& mastered=entry.model->Collections().indexed;
                    return std::any_of(mastered.begin(),mastered.end(),[](const auto& category){return !category.empty();});
                });
            };
            services.createHint=[this](auto id){return hints.Ensure(id);};
            services.cleanupHint=[this](auto id){hints.Cleanup(id);};
            services.console=[this]{
                if(!console)throw std::logic_error("Rml Combat console is unbound");
                return console->GetConsole();
            };
            services.unsubscribeConsole=[this](auto id){
                if(!console)throw std::logic_error("Rml Combat console is unbound");
                console->UnsubscribeConsoleEvents(id);
            };
            services.endCombat=[this](auto token){
                if(!end)throw std::logic_error("Rml Combat End owner is not published");
                end->Run(token);
            };
            services.syncPlayers=[this]{
                if(!writebackStart || !skills.IsConstructed())throw std::logic_error("Rml Combat player writeback is not ready");
                portable::SyncCombatPlayers(writebackStart->Roster(),host.players,host.player_equipment->Instances(),
                    &writebackStart->OriginalData(),&skills);
            };
            services.update=[this](float elapsed){
                for(unsigned i=0;i<6;++i)if(auto view=hints.View(i);view && view->Presented())view->Update(elapsed);
            };
            services.activities=&activities;
            services.activityKeys[endingPage]=[this](auto key){return ending && ending->Key(key);};
            services.mainConsoleToken=mainConsoleToken;
            return CreateRmlCombatSessionWithAction(factory.ui,pages,system,router,context.start,
                RmlCombatStagedPageOwners{timers,host.players,player_events,
                    [live]{auto* battle=live();return battle?&battle->Battle():nullptr;},
                    live,[&actors=context.actors]() -> portable::CombatSkillExecution& {return actors.Skills();},
                    [this]{(void)DispatchChapterCombatRoleClick(activities.Manager());}},
                *host.tutorial,*host.global_settings,factory.reader,std::move(services));
        }
        void RenderUi(){
            factory.vulkan.UiFrames().Draw([this]{
                factory.ui.PrepareDialog();
                factory.ui.DrawCombat(update->Elapsed());
                // A visible hint can outlive the last presented Combat page.
                const auto shown=PageVisibility();
                if(!shown[0] && !shown[1] && !shown[2] && !shown[3] && !quickView->Presented()){
                    for(unsigned i=0;i<6;++i)if(auto view=hints.View(i);view && view->Presented()){view->Draw(0);break;}
                }
            });
        }
        ChapterCombatPlatformInputs MakePlatform(ChapterCombatEffects& effect,ChapterCombatAudio& audio,
            ChapterUiFrameManager& manager,ChapterCombatApplication::InputFactory input){
            if(&manager!=&activities.Manager())throw std::logic_error("foreign Rml Combat activity manager");
            jumpAudioBinding=std::make_unique<ChapterJumpAudioBinding>(host.jump_audio,audio);
            effects=&effect;
            update=std::make_unique<RmlCombatUpdatePlatform>(host,*host.application_states,system,activities,[this]{RenderUi();});
            scene=std::make_unique<ChapterCombatScenePlatform>(host,choice.Services(),
                host.application_states->CombatComposition().Requests(),system,*host.global_game,*host.global_settings,
                camera,activities,runtime);
            catalog=graphics->CreateScreenCatalog(system,effects->Manager());
            if(!catalog)throw std::logic_error("Vulkan Combat screen catalog unavailable");
            gameObject=std::make_unique<ChapterCombatGameObject>(system,effects->Manager(),*host.effect_system_registry,
                camera,*catalog,*host.application_states,geometry);
            managers=std::make_unique<ChapterCombatStartManagers>(system,effects->Manager(),*gameObject);
            matfx=graphics->CreateMatFx(camera,system.Memory(),system.Token());
            if(!matfx)throw std::logic_error("Vulkan Combat MatFX service unavailable");
            cold=std::make_unique<portable::ChapterCombatColdOwner>(system,skills,router,*matfx,host.game_data,
                [this](auto owner,auto callback,auto payload){
                    if(!application || owner!=cold->GetConsole())throw std::logic_error("foreign Rml Combat console event");
                    application->Platform().DispatchConsoleVisual(callback,payload);
                });
            hooks=std::make_unique<ChapterCombatRenderHooksOwner>(system,backend,camera,*effects,geometry,
                CombatRenderUiServices{runtime,[this]{update->RenderUi();},
                    [this]{return ending && ending->ConsoleVisualsBound();},
                    [this]{if(ending)ending->RenderConsole();}},random,router);
            frame=std::make_unique<ChapterCombatFrameAssembly>(host,system,backend,camera,effects->Playback(),
                *hooks,update->SceneUpdateHost(),*catalog,arenaToken,cameraToken,frameMatrix);
            return ChapterCombatPlatformInputs{host,*host.application_states,system,frame->Render(),*hooks,*scene,
                MakeUi(),activities,*cold,camera,runtime,*managers,timers,stats,database,player_events,combat,
                host.player_equipment->Stock(),activation,frame->Models(),hands,router,scheduling,skills,effects->Playback(),
                std::move(input),audio.Listener(),effects->Prepare(),effects->Manager(),formulas,random,effects->Manager().Token(),
                routerToken,arenaToken,cameraToken,
                [this](ChapterCombatStagedContext context){
                    return CreateRmlCombatStagedServices(context,CreateVulkanCombatStagedBindings(
                        factory.vulkan,runtime,factory.assets,factory.reader,[this](auto staged,auto battle){
                            return MakeSession(staged,std::move(battle));
                        }));
                }};
        }
        void BindBattle(ChapterCombatLiveBattle& live){
            auto& platform=application->Platform();
            auto& battle=live.Battle();
            try{
                hooks->BindQuickEnd(live.QuickEnd());quickBound=true;
                control=std::make_unique<portable::CombatManagerControlEvents>(system,effects->Manager(),
                    platform.Start().Registry(),battle.Joint(),router);
                end=std::make_unique<ChapterCombatSystemEnd>(system,battle.Targets(),battle.Attacks(),live.Retirement(),
                    platform.ConsoleAnimations(),[&battle]{battle.EndBorrowers().Retire();},
                    [this,&platform](auto object){
                        if(object!=effects->Manager().Token())throw std::invalid_argument("foreign Rml Combat game object");
                        gameObject->Deinitialize();platform.ActorEffects().ClearOwnedEffects();control->Close();
                    },[this](auto previous){
                        application->Input().Provider().Close();
                        if(callback_slot.GetRenderCallback()!=previous)
                            throw std::logic_error("Rml Combat callback restoration differs");
                    });
                hooks->BindEnd(*end);endBound=true;
                RmlCombatEndingWindowServices windowHints;
                windowHints.acquireHint=[this](auto slot,auto name){return hints.AcquireLevelUp(slot,name);};
                windowHints.cleanupHint=[this](auto token){hints.Cleanup(token);};
                windowHints.releaseHint=[this](auto token){hints.ReleaseLevelUp(token);};
                ChapterCombatEndingLevelUpHints levelHints{
                    [this](auto token,auto flag){
                        if(flag>255u)throw std::invalid_argument("Rml Combat hint flag");
                        hints.SetFlag(token,static_cast<std::uint8_t>(flag));
                    },
                    [this](auto token,auto text,float x,float y,float seconds){hints.ShowLevelUp(token,text,x,y,seconds);}};
                auto overlay=rmlui::CreateDrawOverlayView(factory.vulkan.UiContext(),factory.assets,factory.reader,
                    [this](const auto& submit){factory.vulkan.UiFrames().Draw(submit);});
                ending=std::make_unique<RmlCombatLiveEnding>(RmlCombatLiveEndingInputs{
                    host,runtime,pages,activities,factory.reader,std::move(windowHints),std::move(levelHints),std::move(overlay),
                    platform,live,*end,system,stats,skills,formulas,database,router,*hooks});
                if(endingRequested)ending->SetVisible(true);
            }catch(...){RollbackBattle();throw;}
        }
        void RollbackBattle(){
            if(ending){ending->Close();ending.reset();}
            if(endBound){hooks->UnbindEnd(*end);endBound=false;}
            end.reset();control.reset();
            if(quickBound){
                auto* live=application->Platform().LiveBattle();
                if(!live)throw std::logic_error("Rml Combat QuickEnd outlived its battle");
                hooks->UnbindQuickEnd(live->QuickEnd());
                quickBound=false;
            }
        }
        void ReleaseBorrowers(){
            jumpAudioBinding.reset();
            ending.reset();
            sceneResult.reset();
            if(hooks)hooks->ReleaseBattle();
            end.reset();control.reset();effects=nullptr;
            frame.reset();hooks.reset();
            cold.reset();matfx.reset();managers.reset();gameObject.reset();catalog.reset();
            scene.reset();update.reset();
        }
        void Shutdown(){
            auto& app=*application;
            auto& states=*host.application_states;
            auto& composition=states.CombatComposition();
            if(faulted || composition.States().Faulted() ||
               (composition.States().CurrentStateId()==3u &&
                (composition.Combat().WorldLoaded() || app.Platform().LiveBattle())))
                app.Platform().CleanupInterruptedBattle();
            states.LeaveCombatForShutdown();
            sceneResult.reset();
            if(!states.IsShutdown())states.Shutdown();
            app.Platform().UnbindStagedConsumers();
            app.ClosePlatform();
            ReleaseBorrowers();
            app.Close();
            application=nullptr;
        }
    };

    std::unique_ptr<portable::IChapterDamageFeedback> scene_damage;
    std::unique_ptr<Encounter> current;
    bool debugPartyHealthLock{},debugOneHitKill{};
    Impl(portable::ChapterHost& h,RmlChapterUi& u,Media& m,SdlPlayerPlatform& v,SDL_Window* w,
         std::string a,portable::UiReader read,std::optional<std::uint32_t> s)
        :host(h),ui(u),media(m),vulkan(v),window(w),assets(std::move(a)),reader(std::move(read)),
         skillContext(std::make_shared<ChapterCombatSkillContext>(host,s)),
         scene_damage(CreateRmlSceneDamageFeedback(host,vulkan,assets,reader)){
        if(!host.player_equipment)throw std::logic_error("Rml Combat requires the live equipment owner");
        host.player_equipment->BindSceneRefresh(
            [context=skillContext, refresh=portable::MakeScenePlayerEquipmentRefresh(skillContext->skills)](
                std::uint32_t index, portable::ScenePlayerCombatSource& source, portable::PlayerProgress& progress,
                const std::array<std::uint32_t,6>& equipment,
                std::span<const portable::EquipmentInstance> instances){
                // Keep the rule context alive until the equipment binding is released.
                (void)context;
                refresh(index,source,progress,equipment,instances);
            },portable::MakeScenePlayerEquipmentRefresh(skillContext->skills,true));
    }
};

RmlCombatFactory::RmlCombatFactory(portable::ChapterHost& host,RmlChapterUi& ui,Media& media,
    SdlPlayerPlatform& platform,SDL_Window* window,std::string assets,portable::UiReader reader,std::optional<std::uint32_t> seed)
    :impl_(std::make_unique<Impl>(host,ui,media,platform,window,std::move(assets),std::move(reader),seed)){}
RmlCombatFactory::~RmlCombatFactory()=default;

bool RmlCombatFactory::SupportsSceneRecovery(std::int32_t skill) const {
    // The bootstrap reuses the Combat application across encounters. Its
    // lifetime is not the battle lifetime. ChapterSystemStateOwner enters
    // System (2) only from Scene; check it at menu open and again on apply.
    const auto& p=*impl_;
    return p.host.application_states && p.host.application_states->CurrentStateId()==2u &&
           portable::CanUseSceneRecovery(p.skillContext->skills,skill);
}

bool RmlCombatFactory::ApplySceneRecovery(std::int32_t skill,unsigned selected,bool whole_party) {
    auto& p=*impl_;
    if(!SupportsSceneRecovery(skill))return false;
    return portable::ApplySceneRecovery(p.skillContext->skills,p.host.players,skill,selected,whole_party,
        p.host.player_equipment->Instances());
}

bool RmlCombatFactory::SupportsSceneMagic(std::int32_t magic) const {
    const auto& p=*impl_;
    return p.host.application_states && p.host.application_states->CurrentStateId()==2u &&
           portable::CanUseSceneMagic(p.skillContext->skills,magic);
}
bool RmlCombatFactory::ApplySceneMagic(std::int32_t magic,unsigned caster,unsigned selected) {
    auto& p=*impl_;
    return SupportsSceneMagic(magic) && portable::ApplySceneMagic(p.skillContext->skills,
        p.host.players,magic,caster,selected,p.host.player_equipment->Instances());
}
portable::SceneStuntResult RmlCombatFactory::SceneStunt(std::uint32_t key,unsigned caster,std::optional<unsigned> target) {
    auto& p=*impl_;
    if(!p.host.application_states || p.host.application_states->CurrentStateId()!=2u ||
       !p.host.inventory || !p.host.player_equipment)return portable::SceneStuntResult::unavailable;
    return portable::UseSceneStunt(p.skillContext->skills,p.host.players,*p.host.inventory,
        p.host.player_equipment->Instances(),key,caster,target);
}

std::unique_ptr<portable::IChapterCombatApplication> RmlCombatFactory::Create(){
    auto& owner=*impl_;
    if(owner.current)throw std::logic_error("Rml Combat application already constructed");
    auto encounter=std::make_unique<Impl::Encounter>(owner);
    auto& p=*encounter;
    auto make=[&p](auto& effects,auto& audio,auto& frames,auto input){
        return p.MakePlatform(effects,audio,frames,std::move(input));
    };
    auto application=std::make_unique<ChapterCombatApplication>(*p.host.application_states,*p.host.combat_scripts,
        p.system,p.backend,p.callback_slot,p.window,p.router,
        [&host=p.host](std::string_view path){return host.ReadSound(path);},p.host.context_generation,
        portable::OpenAlDistanceModel::inverse_clamped,
        [&p](auto name){return portable::ReadEffectPlan(*p.documents.Load(name));},
        p.textures,p.host.crt_random,p.host.particle_counts,p.host.effect_preview_counts,p.host.effect_range_random,
        p.effect_audio,owner.media,nullptr,std::move(make),[&p]{p.ReleaseBorrowers();},&p.activities.Manager());
    auto result=std::make_unique<PortableCombatApplication>(std::move(application));
    auto& app=result->Application();
    p.application=&app;
    try{
        p.hooks->BindPlatform(app.Platform());
        p.hooks->BindInput(app.Input());
        app.Platform().BindStagedConsumers([&p](auto& battle){p.BindBattle(battle);},
            [&p]{p.RollbackBattle();},[&p]{
                p.gameObject->Deinitialize();
                p.application->Platform().ActorEffects().ClearOwnedEffects();
            });
    }catch(...){p.Shutdown();throw;}
    owner.current=std::move(encounter);
    return result;
}

void RmlCombatFactory::Retire(portable::IChapterCombatApplication& app){
    auto& p=*impl_;
    auto* application=dynamic_cast<PortableCombatApplication*>(&app);
    if(!p.current || !application || &application->Application()!=p.current->application)
        throw std::invalid_argument("foreign Rml Combat application retirement");
    p.current->Shutdown();
    p.current.reset();
}

void RmlCombatFactory::Tick(float elapsed,const std::function<void(std::uint32_t)>& observeEnd){
    auto* p=impl_->current.get();
    if(!p)return;
    p->ReportSeed();
    if(!p->ending)return;
    try{p->ending->Tick(elapsed);}
    catch(...){p->faulted=true;throw;}
    if(p->ending->Finished()){
        if(observeEnd)observeEnd(p->system.Frame().result);
        p->quickBound=p->endBound=false;
        p->ending.reset();p->end.reset();p->control.reset();
        p->host.application_states->CompleteCombatFrame();
        if(p->update->TakeGameOverRequest())p->host.application_states->TransitionCombatToGameOver();
    }
}

void RmlCombatFactory::ObserveEvent(const SDL_Event& event) noexcept {
    if(auto* p=impl_->current.get()){
        p->application->ObserveEvent(event);
    }
}
bool RmlCombatFactory::DispatchPointer(){
    auto* p=impl_->current.get();
    return p && !p->choice.Visible() && p->application->DispatchPointer();
}
void RmlCombatFactory::ResetTargetPointer() noexcept{impl_->targetPointerPressed=false;}
bool RmlCombatFactory::DispatchTargetPointer(const SDL_Event& event){
    auto* p=impl_->current.get();
    if(event.type==SDL_WINDOWEVENT && (event.window.event==SDL_WINDOWEVENT_FOCUS_LOST || event.window.event==SDL_WINDOWEVENT_LEAVE)){
#if defined(__ANDROID__) || defined(PAL4_IOS)
        if(p)p->selectors.SelectorOutsideTouch(RmlCombatSelectors::TouchPhase::cancel,0,0);
#endif
        impl_->targetPointerPressed=false;return false;
    }
    if(!p || !p->application || p->choice.Visible() ||
#ifdef __SWITCH__
       p->selectors.SelectorVisible()
#else
       !impl_->window
#endif
    ){impl_->targetPointerPressed=false;return false;}
#if defined(__ANDROID__) || defined(PAL4_IOS)
    // SDL's synthetic mouse events represent finger input here. Give the selector
    // modal first refusal before any 3D target or other UI sees the gesture.
    const bool motion=event.type==SDL_MOUSEMOTION;
    const bool touch=motion?event.motion.which==SDL_TOUCH_MOUSEID:
        (event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEBUTTONUP) &&
        event.button.which==SDL_TOUCH_MOUSEID && event.button.button==SDL_BUTTON_LEFT;
    if(touch){
        using Phase=RmlCombatSelectors::TouchPhase;
        int width{},height{};pal4::sdl_game::PointerSize(impl_->window,&width,&height);
        const int x=motion?event.motion.x:event.button.x, y=motion?event.motion.y:event.button.y;
        const auto point=CombatPointerGeometry::MapPointerToResponsiveCanvas(x,y,width,height);
        const auto phase=motion?Phase::move:event.type==SDL_MOUSEBUTTONDOWN?Phase::down:Phase::up;
        if(p->selectors.SelectorOutsideTouch(phase,point?(*point)[0]*800.f:-1.f,point?(*point)[1]*600.f:-1.f)){
            impl_->targetPointerPressed=false;
            return true;
        }
        if(p->selectors.SelectorVisible()){impl_->targetPointerPressed=false;return false;}
    }
#endif
    auto* live=p->application->Platform().LiveBattle();
    if(!live || !live->Battle().Targets().Active()){impl_->targetPointerPressed=false;return false;}
    if(event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT){impl_->targetPointerPressed=true;return false;}
    const bool hover=event.type==SDL_MOUSEMOTION;
    if(hover){
#if defined(__ANDROID__) || defined(PAL4_IOS) || defined(__SWITCH__)
        return false;
#else
        if(event.motion.which==SDL_TOUCH_MOUSEID || event.motion.state || impl_->targetPointerPressed ||
           (!event.motion.xrel && !event.motion.yrel) || p->selectors.SelectorVisible() ||
           p->pages.View(Page::action).Presented() || p->pages.View(Page::ending).Presented())return false;
#endif
    }else if(event.type!=SDL_MOUSEBUTTONUP)return false;
    auto& battle=live->Battle();auto& targets=battle.Targets();
    if(!hover){
        if(event.button.button==SDL_BUTTON_RIGHT){impl_->targetPointerPressed=false;targets.RestartUiControl(p->system,battle.Joint());return true;}
        if(event.button.button!=SDL_BUTTON_LEFT || !std::exchange(impl_->targetPointerPressed,false))return false;
    }
    const int x=hover?event.motion.x:event.button.x,y=hover?event.motion.y:event.button.y;
    int width{},height{};pal4::sdl_game::PointerSize(impl_->window,&width,&height);
    if(width<=0 || height<=0 || x<0 || y<0 || x>=width || y>=height)return false;
    const auto active=p->camera.Activate();
    const auto pose=p->camera.RenderPose(float(width)/height);
    auto& renderer=p->application->Platform().SceneRenderer();
    const auto candidates=targets.Candidates();
    const auto pick=[&](int x,int y){
        if(x<0 || y<0 || x>=width || y>=height)return std::optional<std::uint32_t>{};
        const auto ray=CombatPointerGeometry::MakeRay(pose,{float(x)/width,float(y)/height});
        return PickCombatPointerTarget(candidates,[&](auto id){return targets.IsValidTarget(id) && renderer.HasActiveActor(id);},
            [&](auto id){return renderer.IntersectActorLine(id,ray.ray_start,ray.ray_end);});
    };
    auto actor=pick(x,y);
#if defined(__ANDROID__) || defined(PAL4_IOS) || defined(__SWITCH__)
    const bool useContactBounds=event.button.which==SDL_TOUCH_MOUSEID;
    const float padding=height*.025f;
#else
    constexpr bool useContactBounds=true;
    constexpr float padding=0.f;
#endif
    if(!actor && useContactBounds){
        auto& registry=p->application->Platform().Start().Registry();
        const auto visiblePose=p->backend.device().observedCamera().value_or(pose);
        std::optional<float> best;
        for(const auto candidate:candidates){
            if(!targets.IsValidTarget(candidate) || !renderer.HasActiveActor(candidate))continue;
            auto& model=registry.Kind(candidate)==portable::CombatActorKind::player
                ?registry.Player(candidate).Cache().CurrentSceneModel()
                :registry.Monster(candidate).ModelBinding().SceneModel();
            const auto view=model.View();
            // The original clump collision reads undeformed geometry. A
            // skinned actor (for example a hovering enemy) can be drawn
            // outside those triangles. Use bounds only after an exact miss,
            // with no touch padding for a desktop pointer.
            if(padding==0.f && view.actor.palettes.empty())continue;
            const auto& shape=p->ContactBounds(candidate,view.actor);
            const auto& bounds=shape.box;
            const auto& sphere=shape.sphere;
            if(!bounds || !sphere)continue;
            const auto scale=model.Scale();
            const auto distance=CombatContactDistance(visiblePose,view.position,
                bounds->minimum[1]*scale[1],bounds->maximum[1]*scale[1],
                (*sphere)[3]*std::max(std::abs(scale[0]),std::abs(scale[2])),
                x,y,width,height,padding);
            if(distance && (!best || *distance<*best)){best=distance;actor=candidate;}
        }
    }
    if(hover){
        if(actor && *actor!=targets.CurrentTarget())targets.Select(*actor);
        return false; // Highlight only. Leave ordinary UI motion available.
    }
#if defined(__ANDROID__) || defined(PAL4_IOS) || defined(__SWITCH__)
    constexpr bool allowEmptyClick=false;
#else
    // UI captures have already been handled. A synthetic touchscreen click
    // on a desktop must still hit a target, just like the mobile client.
    const bool allowEmptyClick=event.button.which!=SDL_TOUCH_MOUSEID && !p->selectors.SelectorVisible();
#endif
    return ConfirmCombatPointerTarget(targets,actor,allowEmptyClick,[&](auto id){
        return renderer.HasActiveActor(id) &&
            p->application->Platform().Start().Registry().Kind(id)==portable::CombatActorKind::monster;
    });
}
#if defined(__ANDROID__) || defined(__APPLE__)
bool RmlCombatFactory::CanCycleTarget() const {
    auto* p=impl_->current.get();
    if(!p || !p->application || impl_->targetPointerPressed || p->choice.Visible() ||
       p->selectors.SelectorVisible() || p->pages.View(Page::action).Presented() ||
       p->pages.View(Page::ending).Presented())return false;
    auto* live=p->application->Platform().LiveBattle();
    return live && live->Battle().Targets().CanCycleTarget();
}
#endif
#if defined(__ANDROID__) || defined(PAL4_IOS)
bool RmlCombatFactory::TouchSelectorVisible() const {
    auto* p=impl_->current.get();
    return p && p->application && !p->choice.Visible() && p->selectors.SelectorVisible();
}
bool RmlCombatFactory::JointAttackPromptVisible() const {
    auto* p=impl_->current.get();
    if(!p || !p->application || p->choice.Visible() || p->selectors.SelectorVisible() ||
       p->pages.View(Page::ending).Presented())return false;
    auto& main=p->pages.View(Page::main);
    return main.Presented() && main.IsVisible("ImgJointAttackHint",true);
}
bool RmlCombatFactory::CanUseTouchCommands() const {
    auto* p=impl_->current.get();
    // The action page stays presented behind the modal. Its floating stick
    // and command buttons must not capture the selector's rows or scrollbar.
    if(!p || !p->application || p->choice.Visible() || p->selectors.SelectorVisible())return false;
    auto* live=p->application->Platform().LiveBattle();
    return live && (p->pages.View(Page::action).Presented() || live->Battle().Targets().Active());
}
#endif
bool RmlCombatFactory::DispatchDefendShortcut(){
    auto* p=impl_->current.get();
    return p && !p->choice.Visible() && !p->selectors.SelectorVisible() &&
        p->pages.Activate(Page::action,"BtnDefend");
}
bool RmlCombatFactory::DispatchSubstitution(unsigned slot){
    auto* p=impl_->current.get();
    return p && slot<3 && !p->choice.Visible() && !p->selectors.SelectorVisible() &&
        p->pages.Activate(Page::role,"BtnSubstitution"+std::to_string(slot+1));
}
bool RmlCombatFactory::DispatchAttackShortcut(){
    auto* encounter=impl_->current.get();
    if(!encounter || encounter->choice.Visible() || !encounter->pages.View(Page::action).Presented())
        return false;
    // Original numeric 1 takes the live Action window's attack path.
    return impl_->ui.DispatchCombatKey(2u);
}
void RmlCombatFactory::PumpAudio(){if(auto* p=impl_->current.get())p->application->PumpAudio();}
bool RmlCombatFactory::ChoiceVisible() const {auto* p=impl_->current.get();return p && p->choice.Visible();}
std::optional<std::array<float,2>> RmlCombatFactory::AttackButtonCenter() const {
    auto* encounter=impl_->current.get();
    if(!encounter)return std::nullopt;
    auto& action=encounter->pages.View(Page::action);
    constexpr std::string_view attack="BtnAttack";
    if(!action.Presented() || !action.IsVisible(attack,true) || !action.IsEnabled(attack))
        return std::nullopt;
    const auto [x,y,width,height]=action.Rectangle(attack);
    if(width<=0.f || height<=0.f)return std::nullopt;
    return std::array{x+width*.5f,y+height*.5f};
}
bool RmlCombatFactory::ChoiceKey(std::uint32_t key){auto* p=impl_->current.get();return p && p->choice.Key(key);}
void RmlCombatFactory::ChoicePointerMove(float x,float y){if(auto* p=impl_->current.get())p->choice.PointerMove(x,y);}
void RmlCombatFactory::ChoicePointerDown(){if(auto* p=impl_->current.get())p->choice.PointerDown();}
void RmlCombatFactory::ChoicePointerUp(){if(auto* p=impl_->current.get())p->choice.PointerUp();}
void RmlCombatFactory::ChoicePointerCancel(){if(auto* p=impl_->current.get())p->choice.PointerCancel();}
void RmlCombatFactory::DrawChoice(float elapsed){if(auto* p=impl_->current.get())p->choice.Draw(elapsed);}

void RmlCombatFactory::TestLockPartyHealth(std::int32_t value){
    if(!impl_->current || !impl_->current->application || !impl_->current->application->Platform().LiveBattle())
        throw std::logic_error("Combat test HP lock requires a live battle");
    auto& start=impl_->current->application->Platform().Start();
    const auto* stage=start.StageEntry();
    if(!stage)throw std::logic_error("Combat test HP lock requires a live stage");
    for(const auto actor:stage->PlayerStage())
        start.Registry().Player(actor).LockCurrentHealthForTest(value);
}

bool RmlCombatFactory::ApplyPartyDebug(unsigned flags,bool lock_hp,bool one_hit_kill){
    flags&=7u;
    if(!impl_->current || !impl_->current->application)return false;
    auto* live=impl_->current->application->Platform().LiveBattle();
    if(!live){
        impl_->debugPartyHealthLock=false;impl_->debugOneHitKill=false;
        return false;
    }
    if(flags==0u && !lock_hp && !impl_->debugPartyHealthLock && !one_hit_kill && !impl_->debugOneHitKill)return true;
    auto& roster=impl_->current->application->Platform().Start().Roster();
    for(const auto& entry:roster.Players()){
        auto& model=*entry.model;
        if((flags&1u)!=0u)(void)model.AddCurrentStat(7u,100);
        if((flags&2u)!=0u)(void)model.AddCurrentStat(8u,100);
        if((flags&4u)!=0u)(void)model.AddCurrentStat(9u,100);
        const auto maximum=std::max(0,model.Stat(0u));
        model.SetDebugOneHitKill(one_hit_kill);
        model.SetDebugHealthFloor(lock_hp?std::min(100,maximum):0);
    }
    impl_->debugPartyHealthLock=lock_hp;impl_->debugOneHitKill=one_hit_kill;
    return true;
}

void RmlCombatFactory::TestRestoreLivingPlayerHealth(){
    if(!impl_->current || !impl_->current->application || !impl_->current->application->Platform().LiveBattle())
        throw std::logic_error("Combat test recovery requires a live battle");
    auto& roster=impl_->current->application->Platform().Start().Roster();
    for(const auto& entry:roster.Players()){
        auto& model=*entry.model;
        if(model.CurrentStat(7)>0 && model.CurrentStat(7)<model.Stat(0))
            (void)model.SetCurrentStat(7,model.Stat(0));
    }
}

void RmlCombatFactory::TestSetMonsterHealth(std::int32_t hp){
    if(hp<=0 || !impl_->current || !impl_->current->application ||
       !impl_->current->application->Platform().LiveBattle())
        throw std::logic_error("Combat test health requires a live battle and positive health");
    auto& roster=impl_->current->application->Platform().Start().Roster();
    if(roster.Monsters().empty())throw std::logic_error("Combat test health requires monsters");
    for(const auto& model:roster.Monsters()){
        if(model->CurrentStat(7)<=0)throw std::logic_error("Combat test health requires living monsters");
    }
    for(const auto& model:roster.Monsters()) (void)model->SetCurrentStat(7,hp);
}

void RmlCombatFactory::WriteDebugReport(std::ostream& out) const{
    const auto* current=impl_->current.get();
    auto* platform=current && current->application?&current->application->Platform():nullptr;
    if(platform && !platform->LiveBattle())platform=nullptr;
    sdl_game::WriteCombatDebugReport(out,ObserveInput(),platform?platform->Start().WorldScene():nullptr,
                                   platform?&platform->Start().Roster():nullptr);
}

mods::hud::Snapshot RmlCombatFactory::ObserveHud(const mods::hud::Layout& layout,int width,int height){
    namespace hud=pal4::mods::hud;
    hud::Snapshot result;
    auto* p=impl_->current.get();
    if(!p || !p->application)return result;
    auto& platform=p->application->Platform();
    auto& start=platform.Start();
    auto* live=platform.LiveBattle();
    auto clear=[&]{
        if(p->hudHint)p->pages.ShowMonsterInfo(start.Registry(),0);
        p->hudHint=false;
    };
    if(!layout.monsters)clear();
    if(layout.empty() || !live || !start.StageEntry() || !p->pages.View(Page::main).Presented() ||
       p->pages.View(Page::ending).Presented() || p->choice.Visible() || p->endingRequested ||
       width<=0 || height<=0){clear();return result;}
    auto& scene=platform.SceneRenderer();
    auto pose=scene.OverlayCamera();
    if(!pose)pose=p->backend.device().observedCamera();
    auto& targets=live->Battle().Targets();
    const bool choosing=layout.monsters && targets.Active() && !p->selectors.SelectorVisible();
    auto& registry=start.Registry();
    // Selection is owned by DispatchTargetPointer and the combat controls.
    // A stationary mouse must not override Y, keyboard or gamepad selection.
    const std::uint32_t selected=choosing?targets.CurrentTarget():0;
    auto collect=[&](const auto& stage,const hud::Panel& panel,bool party,std::vector<hud::Subject>& list){
        for(std::size_t slot=0;slot<stage.size() && slot<6;++slot){
            const auto id=stage[slot];
            if(!registry.Contains(id) || !scene.HasActiveActor(id))continue;
            hud::Subject unit;
            unit.slot=static_cast<unsigned>(slot);
            auto read=[&](const auto& model){
                unit.values={hud::Meter{model.CurrentStat(7),model.Stat(0)},
                             hud::Meter{model.CurrentStat(8),100},
                             hud::Meter{model.CurrentStat(9),model.Stat(2)}};
            };
            if(party)read(registry.Player(id));
            else read(registry.Monster(id));
            if(!unit.living())continue;
            if(panel.statuses){
                auto& skills=platform.ActorStart().Skills();
                unit.icons=hud::Icons(skills.StatusIconIds(id,true),skills.StatusIconIds(id,false),panel.iconOrder);
            }
            if(pose && panel.overhead){
                auto& model=party?registry.Player(id).Cache().CurrentSceneModel():
                                  registry.Monster(id).ModelBinding().SceneModel();
                const auto view=model.View();
                auto& shape=p->hudBounds.at((party?6:0)+slot);
                if(shape.id!=id || shape.asset!=&view.actor)
                    shape={id,&view.actor,ActorBindBox(view.actor),ActorBindSphere(view.actor)};
                const auto s=model.Scale();
                const auto& m=view.instance_transform;
                auto head=view.position;
                float bottom=0.f,top=0.f,radius=0.f;
                if(shape.box){
                    bottom=shape.box->minimum[1]*s[1];top=shape.box->maximum[1]*s[1];
                    if(top<bottom)std::swap(top,bottom);
                }
                if(shape.sphere){
                    const auto& sphere=*shape.sphere;
                    radius=sphere[3]*std::max({std::abs(s[0]),std::abs(s[1]),std::abs(s[2])});
                    for(int k=0;k<3;++k)
                        head[k]+=m[k]*sphere[0]+m[4+k]*sphere[1]+m[8+k]*sphere[2];
                    top=std::max(top,head[1]+radius-view.position[1]);
                }
                if(top>bottom){
                    head[1]=view.position[1]+top;
                    unit.anchor=hud::Project(*pose,head,view.position[1],width,height);
                }
            }
            list.push_back(std::move(unit));
        }
        hud::Sort(list,panel.order);
    };
    if(layout.party)collect(start.StageEntry()->PlayerStage(),*layout.party,true,result.party);
    if(layout.monsters){
        const auto& stage=start.StageEntry()->Stage();
        collect(stage,*layout.monsters,false,result.monsters);
        if(choosing && selected && targets.IsValidTarget(selected))
            for(auto& unit:result.monsters)if(stage.at(unit.slot)==selected){
                unit.inspected=true;
                const auto extra=hud::Annotation(*layout.monsters,unit);
                p->pages.ShowMonsterDetails(registry,selected,&extra);
                p->hudHint=true;
                return result;
            }
        clear();
    }
    return result;
}

CombatInputObservation RmlCombatFactory::ObserveInput() const{
    CombatInputObservation result;
    if(!impl_->current)return result;
    auto& p=*impl_->current;
    p.ReportSeed();
    result.selector=p.selectors.Observe();
    if(p.skills.IsConstructed())result.combat_seed=p.skills.Seed();
    if(!p.application)return result;
    result.available=true;result.system_phase=p.system.Frame().phase;result.system_result=p.system.Frame().result;
    const auto config=p.system.Snapshot();result.configured_turn=config.words[0];result.configured_monster=config.words[1];result.configured_result=config.words[4];
    if(p.ending)result.result_step=p.ending->ResultStep();
    if(auto* live=p.application->Platform().LiveBattle()){
        auto& ready=live->PlayerReady();result.control_started=ready.ControlStarted();result.control_actor=ready.ControlActor();
        auto& target=live->Battle().Targets();result.target_active=target.Active();result.target=target.CurrentTarget();
        result.target_valid=result.target_active && result.target && target.IsValidTarget(result.target);
        if(result.target_active)for(const auto candidate:target.Candidates())
            if(target.IsValidTarget(candidate))result.valid_targets.push_back(candidate);
        auto& roster=p.application->Platform().Start().Roster();
        auto& manager=p.application->Platform().Start().ManagerEvents();
        for(const auto& task:live->Battle().Attacks().TaskQueue().Observe())
            result.tasks.push_back({task.task,task.actor,task.ready,task.enabled});
        for(const auto& entry:roster.Players()){
            auto& model=*entry.model;
            CombatActorObservation actor;
            actor.actor=entry.actor;actor.record_id=model.RoleId();actor.player=true;
            actor.facet_state=model.FacetState();actor.turn_count=model.TurnCount();
            if(model.HasModelChild())actor.animation=model.Playback().Action();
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
            auto& model=*roster.Monsters()[n];
            CombatActorObservation actor;
            actor.actor=roster.MonsterActor(n);actor.record_id=static_cast<std::uint32_t>(model.Id());
            actor.facet_state=model.FacetState();actor.turn_count=model.TurnCount();
            if(model.HasModelChild())actor.animation=model.Playback().Action();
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
}
