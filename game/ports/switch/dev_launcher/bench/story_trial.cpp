#include "story_trial.h"
#include "core/session/game_session.h"

#include <cmath>
#include <ostream>
#include <stdexcept>
#include <string>
#include <variant>

namespace pal4::switch_game::bench {
namespace {
[[noreturn]] void Fail(const story_detail::Route& route,std::string_view reason){
    throw std::runtime_error("QA camera "+std::string(route.world)+"/"+std::string(route.logical)+": "+std::string(reason));
}
bool Accepted(const portable::ScriptResponse& response){
    const auto* value=std::get_if<std::int32_t>(&response.value);
    return !response.suspend && value && *value==1;
}
std::array<float,6> View(const portable::GameCameraSystem& camera){
    const auto p=camera.Pose();
    return {p.eye[0],p.eye[1],p.eye[2],p.forward[0],p.forward[1],p.forward[2]};
}
}

void StoryTrial::Step(portable::ChapterHost& h,std::string_view world,std::string_view logical){
    const auto* requested=story_detail::Find(world,logical);
    if(!requested)throw std::invalid_argument("unsupported QA story camera");
    if(!route_){
        route_=requested;
        deadline_=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    }
    if(requested!=route_)Fail(*route_,"trial target changed");
    const auto& r=*route_;
    if(!Ready() && std::chrono::steady_clock::now()>=deadline_)
        Fail(r,"timed out waiting for an idle field and moving camera");
    const bool started=playback_.issued!=0;
    if(h.game && h.game->State()==portable::ScriptState::failed)Fail(r,"field script failed");
    if(!h.application_states || h.application_states->CurrentStateId()!=1u || !h.game ||
       !h.arena || !h.game_camera || !h.camera_tracks || h.loading_visible ||
       !h.players.Prepared() || h.players.GraphicsSuspended() ||
       (h.game_arena && h.game_arena->Waiting()) || h.game->Pending() || h.game->Depth()>1 ||
       (h.game->State()!=portable::ScriptState::idle && h.game->State()!=portable::ScriptState::finished)){
        if(started)Fail(r,"field or script state changed during camera trial");
        return;
    }
    const auto& area=h.arena->description;
    const auto& section=h.arena->runtime_scene.empty()?area.scene:h.arena->runtime_scene;
    // These five entries have identical physical and logical keys. Reject a
    // variant before Prepare, which would otherwise clear a live task queue.
    if(area.id!=r.id || !story_detail::Matches(area.world,r.world) ||
       !story_detail::Matches(area.scene,r.logical) || !story_detail::Matches(section,r.logical))
        Fail(r,"loaded scene does not match the requested camera");
    auto& tracks=*h.camera_tracks;
    if(!portable::ChapterWorldReady(h)){
        if(started || enteredForCamera_)Fail(r,"field not ready for camera");
        if(tracks.Playing() || tracks.Waiting() ||
           !story_detail::NeedsCameraEntry(r,h.game_globals[0],
               h.game->State()==portable::ScriptState::finished,h.game->Depth()))return;
        // Run the normal field entry service once, never set a ready flag
        // or change the donor's story progress. Recheck on the next update.
        if(!h.arena_ready || !h.game_services || !h.game_services->ready_arena)
            Fail(r,"missing arena entry service");
        h.game_services->ready_arena(false);
        enteredForCamera_=true;
        return;
    }
    if(!started){
        if(tracks.Playing() || tracks.Waiting())return;
        if(!Accepted(tracks.Prepare(area.world,area.scene,r.file)))Fail(r,"missing camera file");
        // CameraFollow::Advance would replace the authored target. As in
        // the scripts, suspend follow and obstacle correction for this shot.
        h.players.SetAutoSeek(false);
        h.game_camera->SetCollision(false);
        lastPose_=View(*h.game_camera);
    }else{
        const auto pose=View(*h.game_camera);
        for(float component:pose)if(!std::isfinite(component))Fail(r,"invalid camera pose");
        if(h.game_camera->TracksBound() && pose!=lastPose_)++poseChanges_;
        lastPose_=pose;
    }
    // A real script wait would produce a completion for a non-existent
    // ScriptStack token. Nonblocking playback still updates the listener,
    // and Pump serializes the shots without simulating dialogue delays.
    if(!playback_.Pump(r,tracks.Playing(),tracks.Waiting(),[&](std::string_view name){
        return Accepted(tracks.RunSingle({},name,false)) && tracks.Playing() && tracks.Waiting();
    }))Fail(r,"camera record missing or failed to start");
}

void StoryTrial::Report(std::ostream& out) const {
    out<<"story_trial camera_only=1 original_story_actors_staged=0 dialogue_replayed=0"
       <<" ready="<<Ready()<<" camera_entry="<<enteredForCamera_<<" pose_changes="<<poseChanges_
       <<" issued="<<playback_.issued<<" completed="<<playback_.completed;
    if(route_){
        out<<" scene="<<route_->world<<'/'<<route_->logical<<" file="<<route_->file<<".cam"
           <<" cycles="<<playback_.completed/route_->takes.size()<<" takes=";
        for(std::size_t i=0;i<route_->takes.size();++i)out<<(i?",":"")<<route_->takes[i];
    }
    out<<'\n';
}
}
