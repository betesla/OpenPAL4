#include "staged_services.h"
#include "platform.h"
#include "live_battle.h"
#include "combat_host_services.h"
#include "chapter_combat_gameplay_ui.h"
#include "actor_visual_events.h"
#include "chapter_combat_ui.h"
#include "ui/cegui/cegui_system_initializer.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/session/game_session.h"
#include "core/combat/render_platform.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_start_owner.h"
#include "core/scene/scene_renderer.h"
#include "core/effects/render_backend.h"
#include <stdexcept>

namespace pal4::sdl_game {
namespace {
class SdlStaged final:public IChapterCombatStagedServices {
    ChapterCombatStagedContext context_;
    pal4::CeguiSystemState coordinates_;
    std::unique_ptr<ChapterCombatActorVisualEvents> visuals_;
    std::unique_ptr<ChapterCombatLiveBattle> battle_;
    std::unique_ptr<ChapterCombatGameplayUi> gameplay_;
public:
    explicit SdlStaged(ChapterCombatStagedContext context):context_(context){}
    void CreateVisuals() override {
        auto& in=context_.inputs;
        if(visuals_ || !in.host.scene_renderer || in.host.width<=0 || in.host.height<=0)
            throw std::logic_error("Combat pre-actor visuals require live renderer and dimensions");
        auto& ui=dynamic_cast<ChapterCombatUi&>(in.system_ui);
        pal4::CeguiSystemInitializer::ConfigureCoordinateTransform(coordinates_,in.host.width,in.host.height);
        visuals_=std::make_unique<ChapterCombatActorVisualEvents>(in.system,context_.start,context_.actors.MonsterEvents(),
            in.router,in.camera,in.host.scene_renderer->Backend().device(),ui.Session(),
            [this](const auto& point){return coordinates_.TransformMouseCoordinates(point);});
        visuals_->BindPlayerEvents(in.player_events);
    }
    void CreateBattle() override {
        auto& in=context_.inputs;
        if(battle_ || !visuals_ || !in.host.global_snapshot || !in.host.global_settings ||
           &in.host.global_snapshot->State()!=in.host.global_settings || !in.host.sound_services ||
           !in.host.scene_renderer || !in.host.tutorial)
            throw std::logic_error("Combat battle requires live global settings, sound, tutorial and renderer");
        auto& ui=dynamic_cast<ChapterCombatUi&>(in.system_ui);
        battle_=std::make_unique<ChapterCombatLiveBattle>(ChapterCombatLiveBattleInputs{
            in.system,in.stats,context_.start,context_.actors,in.skill_system,in.player_events,context_.effects,
            in.effect_manager,context_.tasks,in.render.SceneRenderer(),
            in.camera,in.host.scene_renderer->Backend().device(),*visuals_,in.combat_effects,*in.host.sound_services,
            in.router,in.random,in.formulas,in.database,in.original,*in.host.global_snapshot,
            static_cast<unsigned>(in.host.width),static_cast<unsigned>(in.host.height),in.host.trace,
            [this](auto& activity){context_.platform.BindConsoleActivity(activity);},
            [this](auto& activity){context_.platform.UnbindConsoleActivity(activity);},
            [this]{context_.platform.ConsoleAnimations().Reset();},in.host.inventory.get()});
        gameplay_=std::make_unique<ChapterCombatGameplayUi>(ChapterCombatGameplayUiInputs{
            ui,context_.platform.UiFrame(),battle_->Battle(),in.system,context_.start,context_.actors.Skills(),in.player_events,
            in.timed_events,in.host.players,*in.host.tutorial,*in.host.global_settings,in.router,battle_->PlayerReady(),in.original});
    }
    void CloseGameplayUi() override {if(gameplay_){gameplay_->Close();gameplay_.reset();}}
    void CloseBattle() override {if(battle_)battle_->Close();}
    void RetireBattle() override {if(battle_){battle_->Retirement().Run();battle_.reset();}}
    void ReleaseBattle() override {battle_.reset();}
    void CloseVisuals() override {if(visuals_){visuals_->Close();visuals_.reset();}}
    bool HasVisuals()const noexcept override{return bool(visuals_);}
    bool HasGameplayUi()const noexcept override{return bool(gameplay_);}
    ChapterCombatLiveBattle* Battle()const noexcept override{return battle_.get();}
    void DispatchConsole(std::uint32_t callback,std::uint32_t payload) override {
        if(!visuals_)throw std::logic_error("Combat console visual owner is not ready");
        visuals_->DispatchConsole(callback,payload);
    }
    void ShowImmunity(std::uint32_t actor) override {if(!visuals_)throw std::logic_error("Combat visual owner is not ready");visuals_->ShowImmunity(actor);}
};
}
std::unique_ptr<IChapterCombatStagedServices> CreateSdlCombatStagedServices(ChapterCombatStagedContext context){
    return std::make_unique<SdlStaged>(context);
}
}
