#include "rmlui_combat_staged_services.h"
#include "../../app/combat/combat_actor_visual_services.h"
#include "rmlui_combat_session.h"
#include "rmlui_combat_ui_services.h"
#include "rmlui_combat_runtime_slot.h"
#include "../../app/combat/live_battle.h"
#include "../../app/combat/platform.h"
#include "combat_host_services.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/session/game_session.h"
#include "core/combat/render_platform.h"
#include "core/combat/roster_retirement.h"
#include "core/scene/scene_renderer.h"
#include "core/effects/render_backend.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {
class RmlStaged final:public IChapterCombatStagedServices {
    ChapterCombatStagedContext context_;RmlCombatStagedBindings bindings_;
    std::unique_ptr<ICombatActorVisualServices> visuals_;
    std::unique_ptr<ChapterCombatLiveBattle> battle_;
    std::unique_ptr<RmlCombatSession> session_;
    bool stagedPublished_ = false;
public:
    RmlStaged(ChapterCombatStagedContext context,RmlCombatStagedBindings bindings)
        :context_(context),bindings_(std::move(bindings)) {
        if(!bindings_.runtime || &context_.inputs.system_ui!=bindings_.runtime || !bindings_.createVisuals || !bindings_.createSession)
            throw std::invalid_argument("Rml Combat requires live visuals and gameplay session factories");
        session_=bindings_.createSession(context_,[this]{return battle_.get();});
        if(!session_)throw std::logic_error("Rml Combat session factory returned no live owner");
        bindings_.runtime->Bind(*session_);
    }
    ~RmlStaged() override {
        if(session_){
            try { session_->Close(); } catch (...) { std::terminate(); }
            bindings_.runtime->Unbind(*session_);
        }
    }
    void CreateVisuals() override {
        if(visuals_)throw std::logic_error("Rml Combat visuals already exist");
        visuals_=bindings_.createVisuals(context_);
        if(!visuals_)throw std::logic_error("Rml Combat visuals factory returned no owner");
    }
    void CreateBattle() override {
        auto& in=context_.inputs;
        if(battle_ || !visuals_ || !in.host.global_snapshot || !in.host.global_settings ||
           &in.host.global_snapshot->State()!=in.host.global_settings || !in.host.sound_services ||
           !in.host.scene_renderer || !in.host.tutorial)
            throw std::logic_error("Rml Combat requires live staged actors, settings, sound and renderer");
        // All RmlUI hosts use the same visual feedback for combat targets.
        constexpr bool targetEffects=true;
        battle_=std::make_unique<ChapterCombatLiveBattle>(ChapterCombatLiveBattleInputs{
            in.system,in.stats,context_.start,context_.actors,in.skill_system,in.player_events,context_.effects,
            in.effect_manager,context_.tasks,in.render.SceneRenderer(),in.camera,
            in.host.scene_renderer->Backend().device(),*visuals_,in.combat_effects,*in.host.sound_services,
            in.router,in.random,in.formulas,in.database,in.original,*in.host.global_snapshot,
            static_cast<unsigned>(in.host.width),static_cast<unsigned>(in.host.height),in.host.trace,
            [this](auto& value){context_.platform.BindConsoleActivity(value);},
            [this](auto& value){context_.platform.UnbindConsoleActivity(value);},
            [this]{context_.platform.ConsoleAnimations().Reset();},in.host.inventory.get(),targetEffects});
        try {
            session_->PublishStagedPages();
            stagedPublished_ = true;
        } catch (...) {
            session_->RetireStagedPages();
            throw;
        }
    }
    void CloseGameplayUi() override {
        if(session_ && stagedPublished_){session_->RetireStagedPages();stagedPublished_=false;}
    }
    void CloseBattle() override {if(battle_)battle_->Close();}
    void RetireBattle() override {if(battle_){battle_->Retirement().Run();battle_.reset();}}
    void ReleaseBattle() override {battle_.reset();}
    void CloseVisuals() override {if(visuals_){visuals_->Close();visuals_.reset();}}
    bool HasVisuals()const noexcept override{return bool(visuals_);}
    bool HasGameplayUi()const noexcept override{return stagedPublished_;}
    ChapterCombatLiveBattle* Battle()const noexcept override{return battle_.get();}
    void DispatchConsole(std::uint32_t callback,std::uint32_t payload) override {
        if(!visuals_)throw std::logic_error("Rml Combat actor visuals are not ready");
        visuals_->DispatchConsole(callback,payload);
    }
    void ShowImmunity(std::uint32_t actor) override {if(!visuals_)throw std::logic_error("Combat visual owner is not ready");visuals_->ShowImmunity(actor);}
};
}
std::unique_ptr<IChapterCombatStagedServices> CreateRmlCombatStagedServices(
    ChapterCombatStagedContext context,RmlCombatStagedBindings bindings){
    return std::make_unique<RmlStaged>(context,std::move(bindings));
}
}
