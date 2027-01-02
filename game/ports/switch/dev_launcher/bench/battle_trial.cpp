#include "battle_trial.h"

#include "app/combat/factory.h"
#include "core/combat/combat_runtime_owner.h"
#include "core/scripting/script_command_queue.h"
#include "core/session/game_session.h"

#include <ostream>
#include <stdexcept>
#include <string>

namespace pal4::switch_game::bench {
namespace {
[[noreturn]] void Fail(std::string_view area,std::string_view reason){
    throw std::runtime_error("QA CombatWorld/"+std::string(area)+": "+std::string(reason));
}

void RequestEncounter(portable::ChapterHost& h,std::string_view area){
    // Use the exact script services. SetCombatWorld prepares the real Rml
    // application via SetCombatProperty110; EnterState copies its XML request
    // synchronously. Neither command owns a ScriptStack wait or completion.
    auto& scripts=*h.combat_scripts;
    if(!scripts.HandoffBound())Fail(area,"scene has no Combat handoff");
    if(!scripts.PendingMonsters().empty())Fail(area,"script monster queue is not empty");
    const auto story=static_cast<std::int32_t>(h.game_globals[0]);
    const portable::ScriptCall add{92,story,{battle_detail::monster,battle_detail::position}};
    const portable::ScriptCall start{96,story,{std::string(area)}};
    h.trace<<"QA CombatWorld request area="<<area<<" monsters=2501:1,2501:1 story="<<story<<std::endl;
    scripts.Invoke({{1,1},add});
    scripts.Invoke({{1,2},add});
    if(scripts.PendingMonsters().size()!=2)Fail(area,"failed to queue both monsters");
    scripts.Invoke({{1,3},start});
    if(!scripts.PendingMonsters().empty() || h.application_states->CurrentStateId()!=3u ||
       !h.application_states->CombatComposition().IsRuntimeBound())
        Fail(area,"registered Combat state did not accept the request");
}
}

void BattleTrial::Step(portable::ChapterHost& h,std::string_view battle){
    if(area_.empty()){
        area_=CanonicalBattleArea(battle);
        if(area_.empty())throw std::invalid_argument("unsupported QA CombatWorld name");
        deadline_=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    }else if(battle!=area_ && CanonicalBattleArea(battle)!=area_){
        Fail(area_,"trial target changed");
    }
    if(!Ready() && std::chrono::steady_clock::now()>=deadline_)
        Fail(area_,WaitingForActors()?"timed out waiting for live player command and two 2501 models":
                                  "timed out waiting for an idle playable save and Combat bootstrap");
    if(stage_!=Stage::field){
        if(!h.application_states || h.application_states->CurrentStateId()!=3u ||
           !h.application_states->CombatComposition().IsRuntimeBound())
            Fail(area_,"left Combat during trial");
        if(Ready() && !h.application_states->CombatComposition().Combat().WorldLoaded())
            Fail(area_,"Combat world was released during sampling");
        return;
    }
    if(!h.application_states || !h.game || !h.arena)return;
    if(h.application_states->CurrentStateId()==3u)Fail(area_,"unrequested encounter already active");
    const auto state=h.game->State();
    if(state==portable::ScriptState::failed)Fail(area_,"field script failed");
    if(h.application_states->CurrentStateId()!=1u || h.loading_visible ||
       !portable::ChapterWorldReady(h) || !h.players.Prepared() || !h.controller.State().enabled ||
       !h.prepare_combat_application || !h.combat_scripts ||
       (state!=portable::ScriptState::idle && state!=portable::ScriptState::finished) ||
       h.game->Depth()>1 || h.game->Pending() || (h.game_arena && h.game_arena->Waiting()))return;
    RequestEncounter(h,area_);
    stage_=Stage::starting;
}

void BattleTrial::Observe(portable::ChapterHost& h,const sdl_game::CombatInputObservation& view){
    if(!WaitingForActors())return;
    if(!h.application_states || h.application_states->CurrentStateId()!=3u)
        Fail(area_,"expected a presented Combat frame");
    if(view.available && view.system_phase>=6u)Fail(area_,"encounter ended before verification");
    if(!battle_detail::CommandReady(view))return;
    auto& composition=h.application_states->CombatComposition();
    if(!composition.IsRuntimeBound() || !composition.Combat().WorldLoaded())
        Fail(area_,"no live Combat world at player command");
    const auto world=composition.Combat().BorrowWorld();
    if(CanonicalBattleArea(world.Area())!=area_)Fail(area_,"loaded a different CombatWorld");
    if(!world.World().bsp_source || world.World().draws.empty())
        Fail(area_,"loaded CombatWorld has no drawable BSP");
    h.trace<<"QA CombatWorld verified area="<<world.Area()<<" draws="<<world.World().draws.size()
           <<" actors="<<view.actors.size()<<" command_actor="<<view.control_actor
           <<" monsters=2501,2501 phase="<<view.system_phase<<std::endl;
    stage_=Stage::ready;
}
}
