#include "rmlui_combat_live_ending.h"

#include "combat_host_services.h"
#include "../../app/combat/live_battle.h"
#include "../../app/combat/platform.h"
#include "../../app/combat/render_hooks.h"
#include "rmlui_combat_console_visuals.h"
#include "../../app/combat/ending_actor_services.h"
#include "../../core/session/combat_player_ready.h"
#include "core/combat/combat_system_ui.h"
#include "core/combat/battle_session.h"
#include "core/combat/system_owner.h"
#include "core/session/game_session.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_ending_level_effect.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_win_actions.h"
#include "core/inventory/equipment_inventory.h"
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct RmlCombatLiveEnding::Impl {
    RmlCombatLiveEndingInputs in;
    std::unique_ptr<portable::CombatWinActions> win;
    std::unique_ptr<ChapterCombatEndingActorServices> actors;
    std::unique_ptr<portable::CombatEndingLevelEffect> effect;
    std::unique_ptr<RmlCombatConsoleVisuals> visuals;
    std::unique_ptr<RmlCombatEndingSession> ending;
    bool closed{},finished{},ticking{};

    explicit Impl(RmlCombatLiveEndingInputs inputs):in(std::move(inputs)){
        auto& host=in.host;
        auto& platform=in.platform;
        auto& battle=in.battle.Battle();
        auto& start=platform.Start();
        auto& registry=start.Registry();
        auto& actorFactory=platform.ActorStart();
        if(platform.LiveBattle()!=&in.battle || !start.StageEntry() || !host.inventory || !host.player_equipment ||
           !host.sound_services || !host.global_settings || !host.global_snapshot || !host.reward_discovery ||
           host.upgrades.empty() || !in.overlay)
            throw std::invalid_argument("Combat Ending requires live encounter, rewards and overlay owners");
        try{
            win=std::make_unique<portable::CombatWinActions>(in.system,registry,in.skills,battle.ReactionOwner(),
                battle.Attacks().MessageActions(),battle.FendOff(),platform.Tasks(),battle.ActorEvents(),
                [&actorFactory](auto actor){return actorFactory.Motion().FormationPosition(actor);},
                [&registry,this](auto actor){
                    registry.Player(actor).Cache().RestoreRequestedModel(in.router,[this]{(void)in.skills.SkillSystemAddress();});
                });
            actors=std::make_unique<ChapterCombatEndingActorServices>(registry,actorFactory.Skills(),battle.DeathReset(),*win);
            effect=std::make_unique<portable::CombatEndingLevelEffect>(platform.ActorEffects(),
                registry,actorFactory.Motion());
            visuals=std::make_unique<RmlCombatConsoleVisuals>(in.system,*host.sound_services,std::move(in.overlay));
            ChapterCombatEndingLevelUpActions actions{
                [this]{in.platform.ConsoleAnimations().Reset();},
                [this](auto actor){return win->CreateLevelUp(actor);},
                [this](auto task){win->Discard(task);},
                [this](auto actor,auto resource,auto hook){return effect->Spawn(actor,resource,hook);},
                [this](auto token){effect->Reset(token);}};
            ending=std::make_unique<RmlCombatEndingSession>(RmlCombatEndingSessionInputs{
                in.ui,in.pages,in.activities,std::move(in.reader),std::move(in.windowHints),std::move(in.levelHints),
                in.system,in.stats,start,in.skills,actorFactory.Skills(),in.formulas,
                host.game_entries,*host.inventory,host.players,*host.player_equipment,host.player_equipment->Stock().Catalog(),
                in.database,host.upgrades,platform.TimedEvents(),platform.Tasks(),*host.sound_services,in.router,*actors,
                std::move(actions),[this]{return in.battle.PlayerReady().ReadyActor();},
                [this]{BindConsole();visuals->ShowVictory();},
                [this](auto child,auto& tasks,auto& window){BindConsole();visuals->ShowRank(child,tasks,window);},
                [this](auto set,auto image,float scale,float x,float y){
                    BindConsole();visuals->ShowDefeat(set,image,scale,x,y);
                }});
        }catch(...){try{Close();}catch(...){std::terminate();}throw;}
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    void BindConsole(){visuals->Bind(in.platform,in.battle);}
    void RetireBorrowers(){
        if(ending){ending->Close();ending.reset();}
        in.platform.Tasks().Clear();
        if(win){win->Close();win.reset();}
        actors.reset();
        effect.reset();
        if(visuals){visuals->Retire();visuals.reset();}
    }
    void Close(){
        if(closed)return;
        if(ticking || in.platform.Tasks().IsDispatching())
            throw std::logic_error("Combat Ending close during dispatch");
        RetireBorrowers();
        closed=true;
    }
    void Tick(float elapsed){
        if(closed || ticking)throw std::logic_error("Combat Ending tick unavailable");
        ticking=true;
        std::optional<std::uint32_t> result;
        try{ending->Tick(elapsed);result=ending->TakeEndRequest();}
        catch(...){ticking=false;throw;}
        ticking=false;
        if(!result)return;

        RetireBorrowers();
        in.platform.RetireGameplayUi();
        in.hooks.UnbindQuickEnd(in.battle.QuickEnd());
        in.battle.CloseFlow();
        (void)CombatSystemUi::EndSequence(in.system.Token(),*result,in.ui);
        in.hooks.UnbindEnd(in.end);
        in.platform.RetireBattle();
        closed=true;
        finished=true;
    }
};

RmlCombatLiveEnding::RmlCombatLiveEnding(RmlCombatLiveEndingInputs in):impl_(std::make_unique<Impl>(std::move(in))){}
RmlCombatLiveEnding::~RmlCombatLiveEnding()=default;
void RmlCombatLiveEnding::SetVisible(bool visible){
    if(impl_->ending)impl_->ending->SetVisible(visible);
    else if(visible)throw std::logic_error("Combat Ending requests a retired page");
}
bool RmlCombatLiveEnding::Key(std::uint32_t key){return impl_->ending && impl_->ending->Key(key);}
bool RmlCombatLiveEnding::Pointer(const portable::ControlPointerEvent& event){
    return impl_->ending && impl_->ending->Pointer(event);
}
void RmlCombatLiveEnding::Tick(float elapsed){impl_->Tick(elapsed);}
bool RmlCombatLiveEnding::ConsoleVisualsBound() const noexcept{return impl_->visuals && impl_->visuals->Bound();}
void RmlCombatLiveEnding::RenderConsole(){if(impl_->visuals)impl_->visuals->Render();}
std::optional<std::uint32_t> RmlCombatLiveEnding::ResultStep() const{
    return impl_->ending?impl_->ending->ResultStep():std::nullopt;
}
bool RmlCombatLiveEnding::Finished() const noexcept{return impl_->finished;}
void RmlCombatLiveEnding::Close(){impl_->Close();}
}
