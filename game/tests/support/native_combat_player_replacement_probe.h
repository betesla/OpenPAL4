#pragma once
#include "core/combat/native_combat_actor_exit_events.h"
#include "core/combat/native_combat_actor_entry.h"
#include "core/combat/native_combat_actor_retirement.h"
#include "core/combat/native_combat_player_manager.h"
#include "core/combat/native_combat_role_input.h"
#include "core/combat/native_combat_role_state_elements.h"
#include "ui/game/native_control_page_binding.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "core/combat/native_combat_player_model_cache.h"
#include "core/combat/native_combat_player_actor_owner.h"
#include "core/combat/native_combat_player_motion.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_actor_turn_runtime.h"
#include "core/combat/native_combat_world_resources.h"
#include "core/combat/native_combat_system_manager.h"
#include "core/combat/native_combat_system_services.h"
#include "core/combat/native_combat_formula_catalog.h"
#include "core/combat/native_combat_skill_actor_registry.h"
#include "core/inventory/native_inventory_session.h"
#include "core/characters/native_actor_instance_owner.h"
#include "core/characters/native_actor_instance_pool.h"
#include "core/objects/native_animated_actor_asset.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/combat/native_combat_roster_targets.h"
#include "core/combat/native_combat_monster_manager.h"
#include "core/combat/native_combat_event_handlers.h"
#include "core/combat/native_combat_system_image.h"
#include "core/combat/native_skill_record_catalog.h"
#include "core/combat/native_skill_system_services.h"
#include "core/characters/native_monster_record_catalog.h"
#include "core/characters/native_player_collection_values.h"
#include "core/effects/native_effect_scene_session.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <rwcore.h>
#include <rpworld.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::test {
inline void VerifyNativeCombatPlayerReplacement(const std::filesystem::path& root,
    NativePlayerManagerSession& source,const NativeGameDatabase& database,
    INativeSkillSystemServices& system,NativeEffectSceneSession& effects,NativePkFileManagerRuntime& packages,
    NativePalGameIVTextureStorage& game_storage,bool command_substitution=false,
    NativeCeguiUiSession* role_ui=nullptr,std::uintptr_t role_window=0u){
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto reject=[&](auto&& f){bool denied{};try{f();}catch(const std::logic_error&){denied=true;}check(denied,"Player replacement scoped guard");};
    const auto word=[](std::uint32_t a){return *reinterpret_cast<const std::uint32_t*>(a);};
    NativeCombatSystemImage image;NativeScriptEventRouter router;
    NativeCombatWorldResources world(packages,game_storage,image.world);world.Load(root,"CombatWorld","M01");
    std::array<std::uint32_t,100> effect_manager{};effect_manager[96]=effect_manager[98]=0xffffffffu;
    effects.BindCombatEffects(reinterpret_cast<std::uint32_t>(effect_manager.data()),reinterpret_cast<std::uint32_t>(&image),router);
    struct Effects{NativeEffectSceneSession& e;~Effects(){try{e.ClearCombatEffects();e.UnbindCombatEffects();}catch(...){}}} effects_guard{effects};
    NativeInventorySession inventory;inventory.BindDatabase(database);(void)inventory.Start();
    NativeSkillRecordCatalog records(database);NativeMonsterRecordCatalog monster_records(database);NativePlayerCollectionCatalog passive(database);
    NativeCombatSkillActorRegistry registry(router,records,system);NativeCombatPlayerManager players(source,router,system);
    std::array<std::uint32_t,128> game{};
    NativeActorInstancePool pool([]{return false;},[&](std::string_view name){
        auto child=std::make_unique<NativeActorInstanceOwner>();child->Construct(reinterpret_cast<std::uint32_t>(game.data()));
        child->Load(root,name);child->BindHandResources(root,packages,effects,system,[]{return false;});return child;
    });
    NativeCombatMonsterManager monsters(pool,monster_records,records,router,system,registry);
    std::array<std::uint32_t,4> actors{};
    std::vector<std::unique_ptr<NativeCombatPlayerModelCache>> caches;
    std::vector<std::unique_ptr<NativeCombatActorSkillRuntime>> skills;
    std::vector<std::unique_ptr<NativeCombatActorTurnRuntime>> turns;
    for(unsigned n=0;n<4u;++n){
        actors[n]=players.AddPlayer(std::array{0u,1u,3u,2u}[n]);
        caches.push_back(std::make_unique<NativeCombatPlayerModelCache>(players.Actor(actors[n]),pool,inventory,120300));
        skills.push_back(std::make_unique<NativeCombatActorSkillRuntime>(players.Actor(actors[n]),registry,inventory));
        turns.push_back(std::make_unique<NativeCombatActorTurnRuntime>(*caches[n],image,[&]{return world.GeometryQueue();}));
    }
    const auto index=[&](std::uint32_t a){for(unsigned n=0;n<4u;++n)if(actors[n]==a)return n;throw std::invalid_argument("Player replacement fixture actor");};
    NativeCombatFormulaCatalog formulas(database);
    std::vector<NativeCombatActorSkillRuntime*> scheduling_skills;
    for(auto& skill:skills){skill->BindActionProgress(formulas);scheduling_skills.push_back(skill.get());}
    const auto enemy=monsters.CreateMonster(2579u,6u);monsters.Skills(enemy).BindActionProgress(formulas);
    NativeCombatSystemServices scheduling(image,players,monsters,scheduling_skills,system,formulas,
        [&](std::uint32_t a)->INativeCombatPlayerTurnServices&{return *turns[index(a)];},[]{});
    NativeCombatSystemManager scheduler(router,scheduling,image.SystemManagerSlot());
    const auto subscription_count=router.SubscriptionCount();players.Subscribe();
    check(router.SubscriptionCount()==subscription_count,"stage subscription rebind preserves original three handlers");
    const auto pinned=players.CreateFirstIterator();reject([&]{players.Subscribe();});players.DeleteFirstIterator(pinned);
    NativeCombatPlayerMotion motion(players,system,router,[&](std::uint32_t a)->NativeCombatPlayerMotionBinding{const auto n=index(a);return {*caches[n],*skills[n]};});
    NativeCombatRosterTargets targets(reinterpret_cast<std::uint32_t>(&image),players,monsters,effects,router);
    for(unsigned n=0;n<4u;++n)targets.RegisterPlayer(*caches[n],*skills[n]);
    monsters.InitializeMonster(enemy,0u,passive,effects);
    for(unsigned n=0;n<3u;++n)InitializeNativeCombatActor(players.Actor(actors[n]),*caches[n],*skills[n],passive,effects,router,motion,n);
    players.Actor(actors[3]).SetSlot(3u);skills[3]->SetFacetState(0u,false);
    check(players.StageCount()==3u && !word(actors[3]+808u) && !word(actors[3]+1296u),"fourth Player is a genuine unmodeled reserve");
    reject([&]{players.Subscribe();});
    image.State()=3u;
    std::unique_ptr<NativeCombatActorExitEvents> exits;
    NativeCombatEventHandlers handlers(router,image.ActorHandlersSlot(),image.ExtendedHandlersSlot(),
        [&](std::uint32_t owner,std::uint32_t entry,std::uint32_t payload){
            if(entry==0x57b220u){check(exits!=nullptr,"Player death consumer exists");exits->Handle(owner,payload);}
            if(entry==0x57c6c0u){check(exits!=nullptr,"Player substitution consumer exists");exits->HandleSubstitution(owner,payload);}
        });
    exits=std::make_unique<NativeCombatActorExitEvents>(image,handlers,registry,players,monsters,targets,effects,passive,router,
        [](std::uint32_t){throw std::logic_error("Player death does not record Monster progress");},NativeCombatPlayerExitServices{
            [&](std::uint32_t a)->NativeCombatPlayerModelCache&{return *caches[index(a)];},&motion});
    std::vector<std::uint32_t> tokens;std::vector<std::string> trace;unsigned outcomes{};bool fail_leave{};
    if(!command_substitution){
    tokens.push_back(router.Subscribe(router.Key("combat_over"),1u,[&](std::uint32_t){++outcomes;}));
    tokens.push_back(router.Subscribe(router.Key("re_leave_stage"),1u,[&](std::uint32_t p){
        check(word(p)==actors[0]+716u && skills[2]->DeathDispatchActive() && !skills[0]->ExitDispatchActive() && skills[0]->ReplacementRetirementActive(),
              "last Player544 retires a different dead slot0 Player under exact permission");
        reject([&]{players.AddPlayer(0u);});reject([&]{exits->Close();});reject([&]{caches[0]->Close();});
        reject([&]{(void)caches[0]->LeaveStageDuringSkill(router,*skills[0]);});
        trace.push_back("leave_stage");if(fail_leave)throw std::runtime_error("intentional Player replacement leave failure");
    }));
    tokens.push_back(router.Subscribe(router.Key("re_leave_scene"),1u,[&](std::uint32_t p){if(word(p)==actors[0]+716u)trace.push_back("leave_scene");}));
    tokens.push_back(router.Subscribe(router.Key("re_join_stage"),1u,[&](std::uint32_t p){if(word(p)==actors[3]+716u){
        check(word(actors[3]+808u)!=0u && skills[2]->DeathDispatchActive(),"reserve lazily loads a real model before stage join");
        reject([&]{players.ClearActors([](auto){},[](auto){});});trace.push_back("join_stage");
    }}));
    tokens.push_back(router.Subscribe(router.Key("re_join_scene"),1u,[&](std::uint32_t p){if(word(p)==actors[3]+716u)trace.push_back("join_scene");}));
    }
    const auto close=[&]{
        for(auto t:tokens)(void)router.Unsubscribe(t);tokens.clear();exits->Close();handlers.Close();targets.Close();scheduler.Close();
        players.ClearActors([&](std::uint32_t a){const auto n=index(a);(void)RetireNativeCombatActor(players.Actor(a),effects.ContentHandles(),[&]{(void)caches[n]->LeaveStage(router);});},
            [&](std::uint32_t a){const auto n=index(a);caches[n]->Close();skills[n]->Close();});
        monsters.ClearActors(effects);monsters.Close();players.Close();pool.Clear();effects.ClearCombatEffects();effects.UnbindCombatEffects();
    };
    try{
        if(command_substitution){
            const auto owner=handlers.ExtendedAddress();
            const std::array event{actors[0]+716u};const auto payload=reinterpret_cast<std::uint32_t>(event.data());
            exits->HandleSubstitution(owner,0u); // Disabled gate must not decode null.
            reject([&]{exits->HandleSubstitution(handlers.AllAddress(),payload);});
            handlers.SetControlActor(actors[1]);handlers.SetReadyActor(actors[1]);handlers.SetUiControlStarted(true);image.State()=4u;
            reject([&]{exits->HandleSubstitution(owner,0u);});
            const std::array monster_event{enemy+716u};
            reject([&]{exits->HandleSubstitution(owner,reinterpret_cast<std::uint32_t>(monster_event.data()));});
            const auto no_change=[&]{
                const auto input_cursor=players.CreateStageIterator();
                players.WithSubstitutionInputCursor(input_cursor,actors[0],[&]{exits->HandleSubstitution(owner,payload);});
                check(players.StageIteratorActor(input_cursor)==actors[0],"no-reserve input cursor restores selected source");
                players.DeleteStageIterator(input_cursor);
                DispatchNativeCombatRoleSubstitution(players,router,actors[0]);
                check(players.StageCount()==3u && players.Actor(actors[0]).Slot()==0u &&
                      !word(actors[3]+808u) && image.State()==4u && handlers.UiControlStarted() &&
                      handlers.ControlActor()==actors[1] && !players.ActiveIterators(),
                      "57C6C0 without eligible first-roster reserve preserves selection, models and phase");
            };
            skills[3]->SetFacetState(1u,false);no_change();
            skills[3]->SetFacetState(3u,false);no_change();
            skills[3]->SetFacetState(0u,false);players.Actor(actors[3]).SetSlot(2u);no_change();players.Actor(actors[3]).SetSlot(3u);
            const auto before=system.Random();
            tokens.push_back(router.Subscribe(router.Key("re_leave_stage"),1u,[&](std::uint32_t p){
                check(word(p)==actors[0]+716u && !skills[0]->DeathDispatchActive() && !skills[0]->ReplacementRetirementActive(),
                      "voluntary source retirement has no forged death permission");
                reject([&]{exits->HandleSubstitution(owner,payload);});reject([&]{exits->Close();});
                reject([&]{skills[3]->Close();});reject([&]{players.AddPlayer(0u);});
                trace.push_back("leave_stage");if(fail_leave)throw std::runtime_error("intentional substitution leave failure");
            }));
            tokens.push_back(router.Subscribe(router.Key("re_leave_scene"),1u,[&](std::uint32_t){trace.push_back("leave_scene");}));
            tokens.push_back(router.Subscribe(router.Key("re_join_stage"),1u,[&](std::uint32_t p){
                check(word(p)==actors[3]+716u && word(actors[3]+808u)!=0u && !skills[0]->ExitDispatchActive(),
                      "voluntary reserve lazily loads actual model without exit context");
                reject([&]{skills[3]->Close();});trace.push_back("join_stage");
            }));
            tokens.push_back(router.Subscribe(router.Key("re_join_scene"),1u,[&](std::uint32_t){trace.push_back("join_scene");}));
            std::uint32_t command_payload{};
            tokens.push_back(router.Subscribe(router.Key("stop_select_target"),1u,[&](std::uint32_t p){
                check(word(p)==actors[0]+716u,"Role command carries actual actor facet");command_payload=p;trace.push_back("stop");
            }));
            tokens.push_back(router.Subscribe(router.Key("re_close_ui_control"),1u,[&](std::uint32_t p){
                check(p==command_payload && handlers.UiControlStarted(),"substitution close preserves envelope and precedes latch clear");trace.push_back("close");
            }));
            const auto cursor=players.CreateStageIterator(),input_cursor=players.CreateStageIterator();
            reject([&]{players.WithSubstitutionInputCursor(input_cursor,actors[0],[&]{
                reject([&]{players.DeleteStageIterator(input_cursor);});
                reject([&]{players.ResetStageIterator(input_cursor);});
                reject([&]{players.NextStageIterator(input_cursor);});
                exits->HandleSubstitution(owner,payload);
            });});
            check(players.StageIteratorActor(input_cursor)==actors[0],"foreign cursor failure restores input cursor");
            players.DeleteStageIterator(input_cursor);players.DeleteStageIterator(cursor);
            check(!players.ActiveIterators() && !skills[0]->ExitDispatchActive(),"stage cursor rejection releases voluntary pins");
            fail_leave=true;bool failed{};
            try{DispatchNativeCombatRoleSubstitution(players,router,actors[0]);}catch(const std::runtime_error& e){failed=std::string_view(e.what())=="intentional substitution leave failure";}
            check(failed && !players.ActiveIterators() && players.Actor(actors[0]).Slot()==0u && handlers.UiControlStarted(),
                  "voluntary leave failure unwinds manager, registry and selection permits");
            fail_leave=false;trace.clear();skills[1]->SetActionProgress(42.0f);
            // Enter through the actual shared handler catalog and event bus.
            if(role_ui){
                check(role_window && role_ui->HasUiPresentation(),"Role pointer component needs real host/view");
                check(role_ui->LoadOriginalCombatLayouts(root),"Role component original layouts");
                std::array<std::uint32_t,131> role_image{};
                NativeCombatRoleStateElements elements(*role_ui,role_image);
                NativeCombatRoleInput input(elements,role_image,players,router);
                const auto view=elements.Presentation()->view;
                // Component setup supplies the clicked source identity; the
                // actual event consumers still own all roster/model changes.
                elements.SetSubstitutionActor(role_image[64],actors[0]);
                const auto menu_visible=role_ui->UiPresentation()->Visible();
                role_ui->UiPresentation()->SetVisible(false);view->SetPresented(true);
                const auto name=elements.Presentation()->Name(role_image[64]);
                const auto bounds=view->Rectangle(name);bool hit{};
                for(int y=int(bounds[1])+1;y<bounds[1]+bounds[3]&&!hit;++y)
                    for(int x=int(bounds[0])+1;x<bounds[0]+bounds[2];++x)
                        if(view->HitControl(float(x),float(y))==name){
                            const auto point=MAKELPARAM(x,y);const auto window=reinterpret_cast<HWND>(role_window);
                            const auto send=[&](unsigned message){check(role_ui->ProcessMouseMessage(window,message,
                                message==WM_LBUTTONDOWN?MK_LBUTTON:0u,point),"Role command ordinary native pointer");};
                            send(WM_MOUSEMOVE);send(WM_LBUTTONDOWN);
                            (void)role_ui->UiPresentation()->ProcessMessage(role_window,WM_CANCELMODE,0u,0);
                            (void)role_ui->ProcessMouseMessage(window,WM_LBUTTONUP,0u,point);
                            elements.RethrowError();
                            check(players.Actor(actors[0]).Slot()==0u && trace.empty() && !players.ActiveIterators(),
                                "Role cancelled pointer preserves actual roster and models");
                            send(WM_MOUSEMOVE);send(WM_LBUTTONDOWN);send(WM_LBUTTONUP);elements.RethrowError();
                            hit=true;break;
                        }
                check(hit,"Role source button hit for real substitution");
                input.Close();elements.Close();
                check(!view->Snapshot().document_open,"Role input unbind and document retirement");
                role_ui->UiPresentation()->SetVisible(menu_visible);
                std::cout<<"Native Role substitution pointer: actual Win32 input/cancel, original command consumer and document retirement pass (four-role component, not natural battle)\n";
            }else DispatchNativeCombatRoleSubstitution(players,router,actors[0]);
            check(players.StageCount()==3u && players.Count()==4u && players.Actor(actors[0]).Slot()==6u &&
                  !word(actors[0]+808u) && players.Actor(actors[3]).Slot()==0u && word(actors[3]+828u)==1u &&
                  caches[3]->Current().Asset() && skills[1]->ActionProgress()==0.0f && !handlers.UiControlStarted() && image.State()==2u,
                  "57C6C0 swaps actual Player payloads and resets selected actor rather than requested actor");
            check(trace==std::vector<std::string>{"leave_stage","leave_scene","join_stage","join_scene","stop","close"} &&
                  !players.ActiveIterators() && !targets.ActiveIterators(),"voluntary original event order and cursor cleanup");
            for(auto t:tokens)(void)router.Unsubscribe(t);tokens.clear();
            handlers.SetControlActor(0u);handlers.SetUiControlStarted(true);image.State()=5u;
            const std::array reverse{actors[3]+716u};
            exits->HandleSubstitution(owner,reinterpret_cast<std::uint32_t>(reverse.data()));
            check(players.Actor(actors[0]).Slot()==0u && players.Actor(actors[3]).Slot()==6u &&
                  handlers.UiControlStarted() && image.State()==5u && !players.ActiveIterators(),
                  "null selected actor keeps latch and phase after successful reverse substitution");
            auto actual=system.Random(),reference=before;
            for(unsigned n=0;n<624u;++n)check(actual.Next()==reference.Next(),"voluntary replacement consumes no MT");
            close();check(!registry.Count() && !pool.CachedCount(),"voluntary replacement ownership balances");
            std::cout<<"Native Player substitution57C6C0: disabled/malformed/no-reserve gates, actual first roster, real models, cursor/reentry guards, leave failure/retry, selected-other/null, reverse replacement, event order and no MT pass (not paired battle acceptance)\n";
            return;
        }
        const auto before=system.Random();
        for(unsigned n=0;n<2u;++n){(void)skills[n]->SetCurrentStat(7u,0);skills[n]->BecomeDead(actors[n],passive,turns[n].get());}
        check(players.StageCount()==3u && players.Actor(actors[0]).Slot()==0u && !word(actors[3]+808u),"earlier deaths keep stage while another Player is ready");
        (void)skills[2]->SetCurrentStat(7u,0);
        skills[2]->SetFacetState(3u,false);monsters.Skills(enemy).SetActionProgress(64.0f);
        (void)scheduler.Update(0.0f);check(scheduler.Active(),"actual pending last Player death pauses scheduling");
        const auto cursor=players.CreateStageIterator();reject([&]{skills[2]->BecomeDead(actors[2],passive,turns[2].get());});players.DeleteStageIterator(cursor);
        check(!skills[0]->ReplacementRetirementActive() && !skills[2]->DeathDispatchActive() && !players.ActiveIterators() && !targets.ActiveIterators(),
              "non-exhausted external stage cursor rejects and unwinds actual544");
        fail_leave=true;bool failed{};
        try{skills[2]->BecomeDead(actors[2],passive,turns[2].get());}catch(const std::runtime_error& e){failed=std::string_view(e.what())=="intentional Player replacement leave failure";}
        check(failed && !players.ActiveIterators() && !targets.ActiveIterators() && !skills[0]->ReplacementRetirementActive() && players.Actor(actors[0]).Slot()==0u,
              "leave failure releases exact source permission and both cursor families");
        fail_leave=false;trace.clear();skills[2]->BecomeDead(actors[2],passive,turns[2].get());
        check(players.Count()==4u && registry.Count()==5u && players.StageCount()==3u && players.Actor(actors[0]).Slot()==6u && !word(actors[0]+808u),
              "replacement retires payload and stage without destroying first owners");
        check(players.Actor(actors[3]).Slot()==0u && word(actors[3]+828u)==1u && skills[3]->CurrentStat(7u)>0 &&
              caches[3]->Current().Asset() && word(actors[3]+808u)==caches[3]->Current().Address() && caches[3]->Count()==1u,
              "unmodeled fourth Player now owns real cache, model, living stats and slot0");
        check(trace==std::vector<std::string>{"leave_stage","leave_scene","join_stage","join_scene"} && !outcomes &&
              !players.ActiveIterators() && !targets.ActiveIterators() && !skills[2]->DeathDispatchActive(),
              "Player replacement preserves original leave/join order and prevents premature defeat");
        check(scheduler.AllObjectsReady() && !scheduler.Active() && scheduler.Objects().size()==2u,
              "reserve stage entry must resume the actual paused SystemManager without a synthetic refresh");
        auto actual=system.Random(),reference=before;
        for(unsigned n=0;n<624u;++n)check(actual.Next()==reference.Next(),"Player death and reserve entry consume no MT");
        close();check(!registry.Count() && !pool.CachedCount(),"Player replacement resource ownership balances");
        std::cout<<"Native Player replacement: actual4 roles/3 slots, different544 source and retired slot0, lazy reserve model, exhausted cursor mutation, leave failure/retry, exact events, actual SystemManager pause/resume, no MT and cleanup pass (not full renderer/battle verification)\n";
    }catch(...){try{close();}catch(...){}throw;}
}
}
