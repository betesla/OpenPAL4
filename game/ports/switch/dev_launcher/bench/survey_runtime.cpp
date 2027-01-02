#include "survey_runtime.h"
#include "app/sdl/player_host.h"
#include "core/session/game_session.h"
#include "rmlui_combat_factory.h"
#include <ostream>
#include <switch/arm/counter.h>

namespace pal4::switch_game::bench {
void SurveyRuntime::Steer(portable::ChapterHost& h,float& x,float& y) {
    if (!started_ || (entry.mode!="gate" && !entry.Walking())) return;
    if (!h.game_camera || !h.controller.State().enabled || !h.controller.State().actor)
        throw std::runtime_error("walk control lost");
    const auto pose=h.game_camera->Pose();
    const auto& p=h.players.Slots()[*h.controller.State().actor].position;
    if (entry.Walking()) {
        walk_.Steer({p[0],p[1],p[2]},pose.right,pose.forward,x,y);
        return;
    }
    gate_.Input(armGetSystemTick(),armGetSystemTickFreq(),{p[0],p[1],p[2]},pose.right,pose.forward,x,y);
}
void SurveyRuntime::Step(portable::ChapterHost& h) {
    if (entry.mode=="battle") battle_.Step(h,entry.area);
    else if (entry.mode=="story") story_.Step(h,entry.world,entry.logical);
}

void SurveyRuntime::Presented(portable::ChapterHost& h,sdl_game::PlayerHost& host,
                              vulkan::RmlCombatFactory* factory) {
    const bool native=nativeFrame_;
    nativeFrame_=false;
    if (entry.mode=="battle") {
        if (h.application_states && h.application_states->CurrentStateId()==3u &&
            battle_.WaitingForActors() && factory)
            battle_.Observe(h,factory->ObserveInput());
        if (!battle_.Ready()) return;
    } else {
        if (!h.application_states || h.application_states->CurrentStateId()!=1u ||
            h.loading_visible || !portable::ChapterWorldReady(h)) {
            if (started_) throw std::runtime_error("left survey field during capture");
            return;
        }
        const auto& desc=h.arena->description;
        const auto& logical=h.arena->runtime_scene.empty()?desc.scene:h.arena->runtime_scene;
        if (!entry.Matches(entry.world,desc.world) || !entry.Matches(entry.area,desc.scene) ||
            !entry.Matches(entry.logical,logical))
            throw std::runtime_error("wrong survey field: "+desc.world+"/"+desc.scene+"/"+logical);
        if (entry.mode=="story") {
            if (!story_.Ready()) return;
        } else {
            const bool enabled=h.controller.State().enabled;
            if (!started_ && !enabled) return;
            control_.Observe(entry,enabled,!enabled && h.game && desc.id==272 &&
                h.game->ContainsCall("M11","void func7001()"));
        }
    }
    if (!started_) {
        started_=true;
        progress_=h.game_globals[0];
        host.PresentedScene(entry.world,entry.logical,progress_,entry.mode!="story",h.trace);
    }
    if(!native)throw std::runtime_error("missing native 1280x720 scene viewport");
    if(entry.Walking()) {
        if (!h.game_camera || !h.controller.State().actor) throw std::runtime_error("missing walk pose");
        const auto& p=h.players.Slots()[*h.controller.State().actor].position;
        walk_.Observe(armGetSystemTick(),armGetSystemTickFreq(),{p[0],p[1],p[2]},h.game_camera->Pose().forward);
    }
    ++presented_;
}

void SurveyRuntime::Report(std::ostream& out) const {
    out<<"survey "<<entry.name<<" world="<<entry.world<<" area="<<entry.area
       <<" logical="<<entry.logical<<" mode="<<entry.mode<<" story="<<progress_
       <<" viewport=1280x720 verified_frames="<<presented_;
    if (const auto frames=control_.StormFrames())
        out<<" storm_frames="<<frames<<" control_restored=1";
    if (entry.Screening()) out<<" screening=9";
    out<<" shadows="<<(entry.OriginalShadows()?"original":"off")<<" dat="<<entry.digest<<'\n';
    if (entry.mode=="story") story_.Report(out);
    if (entry.mode=="gate") gate_.Report(out);
    if (entry.Walking()) walk_.Report(out,presented_,entry.mode);
}
} // namespace pal4::switch_game::bench
