#include "live_ending.h"
#include "live_battle.h"
#include "platform.h"
#include "combat_host_services.h"
#include "combat_system_end.h"
#include "render_hooks.h"
#include "chapter_combat_ui.h"
#include "chapter_combat_console_visuals.h"
#include "ending_actor_services.h"
#include "chapter_combat_ending_session.h"
#include "combat_player_ready.h"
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
struct ChapterCombatLiveEnding::Impl {
    ChapterCombatLiveEndingInputs in;
    std::unique_ptr<portable::CombatWinActions> win;
    std::unique_ptr<ChapterCombatEndingActorServices> actors;
    std::unique_ptr<portable::CombatEndingLevelEffect> effect;
    std::unique_ptr<ChapterCombatEndingSession> ending;
    bool console_bound{},external_bound{},end_bound{},closed{},finished{},ticking{};
    explicit Impl(ChapterCombatLiveEndingInputs value):in(std::move(value)){
        auto& host=in.host;auto& platform=in.platform;auto& battle=in.battle.Battle();
        auto& start=platform.Start();auto& registry=start.Registry();auto& factory=platform.ActorStart();
        if(platform.LiveBattle()!=&in.battle || !start.StageEntry() || !host.inventory || !host.player_equipment ||
           !host.sound_services || !host.global_settings || !host.global_snapshot || !host.reward_discovery || host.upgrades.empty())
            throw std::invalid_argument("Combat Ending requires live battle, saved rewards and global settings owners");
        try{
            win=std::make_unique<portable::CombatWinActions>(in.system,registry,in.skills,battle.ReactionOwner(),
                battle.Attacks().MessageActions(),battle.FendOff(),platform.Tasks(),battle.ActorEvents(),
                [&factory](auto actor){return factory.Motion().FormationPosition(actor);},
                [&registry,this](auto actor){registry.Player(actor).Cache().RestoreRequestedModel(in.router,[this]{(void)in.skills.SkillSystemAddress();});});
            actors=std::make_unique<ChapterCombatEndingActorServices>(registry,factory.Skills(),battle.DeathReset(),*win);
            effect=std::make_unique<portable::CombatEndingLevelEffect>(platform.ActorEffects(),registry,factory.Motion());
            ChapterCombatEndingLevelUpActions actions{
                [this]{in.platform.ConsoleAnimations().Reset();},[this](auto actor){return win->CreateLevelUp(actor);},
                [this](auto task){win->Discard(task);},[this](auto actor,auto resource,auto hook){return effect->Spawn(actor,resource,hook);},
                [this](auto token){effect->Reset(token);}};
            in.ui.BindEndCombat([this](auto token){in.end.Run(token);});end_bound=true;
            ChapterCombatEndingSessionInputs inputs{in.ui,platform.UiFrame(),platform.Hints(),in.system,in.stats,start,in.skills,
                factory.Skills(),in.formulas,host.game_entries,*host.inventory,host.players,*host.player_equipment,
                host.player_equipment->Stock().Catalog(),in.database,host.upgrades,platform.TimedEvents(),platform.Tasks(),
                *host.sound_services,in.router,*actors,std::move(actions),[this]{return in.battle.PlayerReady().ReadyActor();},
                [this]{BindConsole();in.visuals.ShowVictory();},
                [this](auto child,auto& tasks,auto& window){BindConsole();in.visuals.ShowRank(child,tasks,window,in.system);},
                [this](auto set,auto image,float scale,float x,float y){BindConsole();in.visuals.ShowDefeat(set,image,scale,x,y);},
                in.ui.MainActivityHandler()};
            ending=std::make_unique<ChapterCombatEndingSession>(std::move(inputs));
        }catch(...){try{Close();}catch(...){std::terminate();}throw;}
    }
    void BindConsole(){
        if(external_bound)return;
        in.battle.ReleaseConsoleActivity();in.platform.BindConsoleActivity(in.visuals);console_bound=true;
        try{
            auto& console=in.platform.ConsoleAnimations();
            in.visuals.BindExternalQueue(in.system.Memory(),[&console](auto item,bool owned,bool delayed){console.Add(item,owned,delayed);},
                [&console]{console.Reset();},[&console](float dt){console.Update(dt);},[&console]{(void)console.Dispatch(0u);});
            external_bound=true;
        }catch(...){in.platform.UnbindConsoleActivity(in.visuals);console_bound=false;throw;}
    }
    void RetireBorrowers(){
        if(ending){ending->Close();ending.reset();}
        in.platform.Tasks().Clear();
        if(win){win->Close();win.reset();}
        actors.reset();effect.reset();
        if(external_bound){in.visuals.Reset();in.visuals.UnbindExternalQueue();external_bound=false;}
        if(console_bound){in.platform.UnbindConsoleActivity(in.visuals);console_bound=false;}
    }
    void Close(){
        if(closed)return;
        if(ticking || in.platform.Tasks().IsDispatching())throw std::logic_error("Combat Ending close during dispatch");
        RetireBorrowers();if(end_bound){in.ui.UnbindEndCombat();end_bound=false;}closed=true;
    }
    void Tick(float elapsed){
        if(closed || ticking)throw std::logic_error("Combat Ending tick unavailable");
        ticking=true;std::optional<std::uint32_t> result;
        try{ending->Tick(elapsed);result=ending->TakeEndRequest();}catch(...){ticking=false;throw;}
        ticking=false;if(!result)return;
        RetireBorrowers();in.platform.RetireGameplayUi();in.hooks.UnbindQuickEnd(in.battle.QuickEnd());in.battle.CloseFlow();
        (void)pal4::CombatSystemUi::EndSequence(in.system.Token(),*result,in.ui);
        in.hooks.UnbindEnd(in.end);
        if(end_bound){in.ui.UnbindEndCombat();end_bound=false;}
        in.platform.RetireBattle();closed=true;finished=true;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
ChapterCombatLiveEnding::ChapterCombatLiveEnding(ChapterCombatLiveEndingInputs inputs):impl_(std::make_unique<Impl>(std::move(inputs))){}
ChapterCombatLiveEnding::~ChapterCombatLiveEnding()=default;
void ChapterCombatLiveEnding::Tick(float elapsed){impl_->Tick(elapsed);}
void ChapterCombatLiveEnding::Close(){impl_->Close();}
bool ChapterCombatLiveEnding::Finished()const noexcept{return impl_->finished;}
std::optional<std::uint32_t> ChapterCombatLiveEnding::ResultStep()const{
    return impl_->ending?impl_->ending->ResultStep():std::nullopt;
}
}
