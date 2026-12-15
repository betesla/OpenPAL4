#pragma once

#include "mainline_waypoint_input.h"
#include <cstdint>
#include <istream>
#include <map>
#include <string>

namespace pal4::graphics::test {
enum class SdlRouteOrigin {new_game, original_save};

// Read-only observations from the SDL application's live ChapterHost.
struct SdlRouteObservation {
    std::string world, scene;
    float x{}, z{}, yaw{};
    bool camera_relative{};
    bool camera_subtracts_right{};
    std::array<float,3> camera_right{},camera_forward{};
    std::optional<std::array<float,2>> bow_position;
    bool bow_selected{};
    int story{};
    bool controller_enabled{}, script_idle{}, dialog_visible{}, tutorial_visible{};
    bool combat_active{};
    bool live_free_field{};
};

struct SdlRouteSample {
    MainlineInput input{};
    bool confirm_edge{};
    bool finished{};
    std::string boundary, route;
    std::size_t waypoint{};
};

// Diagnostic inputs only. The caller routes axes and confirmation through the
// same SDL application input paths as a user and owns frame/time limits.
class SdlNormalRouteInput {
    MainlineInputPlan plan_;
    MainlineSceneWaypointInput waypoints_;
    SdlRouteOrigin origin_;
    std::uint32_t step_{}, unlocked_{}, walk_{}, post_{}, route_frames_{}, wait_frames_{};
    std::uint32_t ready_wait_limit_{6000};
    bool walking_{}, aligned_{}, bow_completed_{}, finished_{};
    std::string boundary_,last_ready_scene_,active_route_;
    std::map<std::string,unsigned,std::less<>> scene_visits_;
public:
    SdlNormalRouteInput(std::istream& plan, std::istream& waypoints,SdlRouteOrigin origin=SdlRouteOrigin::new_game,
                        std::uint32_t ready_wait_limit=6000u)
        : plan_(plan), waypoints_(waypoints),origin_(origin),ready_wait_limit_(ready_wait_limit) {
        if(!ready_wait_limit_)throw std::invalid_argument("route ready wait limit must be positive");
    }

    SdlRouteSample Sample(const SdlRouteObservation& state) {
        SdlRouteSample result;
        if (finished_) { result.finished=true; result.boundary=boundary_; return result; }
        if (state.combat_active) {
            finished_=true; boundary_="combat_input_handoff";
            result.finished=true; result.boundary=boundary_; return result;
        }
        if (++step_ > 6000u + plan_.Frames() + 24000u) {
            finished_=true; boundary_="step_budget_reached";
            result.finished=true; result.boundary=boundary_; return result;
        }
        result.confirm_edge=(state.dialog_visible || state.tutorial_visible) && step_%15u==0u;
        // Imported saves may start in any scene covered by the supplied route.
        // This selects ordinary navigation only after observing the live scene.
        if(origin_==SdlRouteOrigin::original_save && !bow_completed_ &&
           state.scene!="Q01" && !(state.world=="M01" && state.scene=="1") &&
           (waypoints_.Contains(state.scene) || (state.scene=="1" && waypoints_.Contains(state.world)))){
            walking_=aligned_=bow_completed_=true;walk_=180;post_=plan_.Frames();wait_frames_=0;
        }
        // A real imported save can already be past the bow sequence. This
        // selects navigation inputs only; it is never NewGame opening evidence.
        if(origin_==SdlRouteOrigin::original_save && !bow_completed_ && state.story>=10300 &&
           ((state.world=="Q01" && state.scene=="Q01") || (state.world=="M01" && state.scene=="1"))){
            walking_=aligned_=bow_completed_=true;post_=plan_.Frames();wait_frames_=0;
        }
        // The retained imported Q01 save has a verified forward approach into
        // the cave. Do not steer back toward the NewGame outdoor route origin.
        if(origin_==SdlRouteOrigin::original_save && bow_completed_ && state.world=="M01" && state.scene=="1")walk_=180;
        if (!walking_) {
            const bool unlocked=state.scene=="Q01" && state.controller_enabled && state.script_idle;
            unlocked_=unlocked?unlocked_+1u:0u;
            if (unlocked_==64u) walking_=true;
            return result;
        }
        if (walk_<180u) {
            result.input.y=walk_<120u?1.f:0.f;
            ++walk_; return result;
        }
        if (!aligned_) {
            if (state.scene!="N01" || !state.controller_enabled || !state.script_idle ||
                state.dialog_visible || state.tutorial_visible) {
                if (++wait_frames_>6000u) { finished_=true; boundary_="house_entry_ready_budget_reached"; }
            } else {
                wait_frames_=0;
                if(state.camera_relative && state.bow_position){
                    if(state.bow_selected){
                        result.input.confirm=true;
                        aligned_=true;
                        post_=plan_.Frames();
                        route_frames_=0;
                    }else{
                        const float dx=(*state.bow_position)[0]-state.x,dz=(*state.bow_position)[1]-state.z;
                        const auto& right=state.camera_right;
                        const auto& forward=state.camera_forward;
                        const float det=forward[0]*right[2]-right[0]*forward[2];
                        if(std::abs(det)<1e-5f)throw std::invalid_argument("degenerate bow approach basis");
                        const float ix=(dx*forward[2]-forward[0]*dz)/det;
                        const float iy=(right[2]*dx-right[0]*dz)/det;
                        const float magnitude=std::max(std::abs(ix),std::abs(iy));
                        if(magnitude>0.f)result.input={.7f*ix/magnitude,.7f*iy/magnitude,false};
                        if(++route_frames_>6000u){finished_=true;boundary_="bow_approach_budget_reached";}
                    }
                    result.finished=finished_;result.boundary=boundary_;
                    return result;
                }
                constexpr float x=-214.201004f, z=4.823752f, yaw=239.996841f;
                const float dx=x-state.x, dz=z-state.z;
                const float heading=std::atan2(dx,dz)*180.f/3.14159265358979323846f;
                const float error=std::remainder((std::hypot(dx,dz)>10.f?heading:yaw)-state.yaw,360.f);
                if (std::abs(error)>2.5f) result.input.x=error>0?1.f:-1.f;
                else if (std::hypot(dx,dz)>10.f) result.input.y=1.f;
                else { aligned_=true; route_frames_=0; }
                if (++route_frames_>6000u) { finished_=true; boundary_="house_alignment_budget_reached"; }
            }
            result.finished=finished_; result.boundary=boundary_; return result;
        }
        if (post_<plan_.Frames()) {
            result.input=*plan_.At(post_++);
            return result;
        }
        if (!bow_completed_ && state.story>=10300 && state.scene=="Q01") {
            bow_completed_=true; wait_frames_=0;
        }
        if (!bow_completed_) {
            if (++wait_frames_>6000u) { finished_=true; boundary_="bow_completion_not_observed"; }
            result.finished=finished_; result.boundary=boundary_; return result;
        }
        const bool ready=state.controller_enabled && (state.script_idle || state.live_free_field) &&
            !state.dialog_visible && !state.tutorial_visible;
        const auto default_route=state.scene=="1" && !waypoints_.Contains(state.scene) &&
            waypoints_.Contains(state.world)?state.world:state.scene;
        if(ready){
            const auto identity=state.world+"/"+state.scene;
            if(last_ready_scene_!=identity){
                last_ready_scene_=identity;
                const auto visit=++scene_visits_[identity];
                active_route_=default_route;
                if(visit>1){
                    const auto repeated=default_route+"-"+std::to_string(visit);
                    if(waypoints_.Contains(repeated))active_route_=repeated;
                }
            }
        }
        result.route=ready?active_route_:default_route;
        if (!ready) {
            if (++wait_frames_>ready_wait_limit_) { finished_=true; boundary_="waypoint_ready_budget_reached"; }
        } else if (!waypoints_.Contains(result.route)) {
            finished_=true; boundary_="waypoint_scene_route_missing:"+state.world+"/"+state.scene;
        } else {
            wait_frames_=0;
            auto inputRight=state.camera_right;
            if(state.camera_subtracts_right)for(auto& value:inputRight)value=-value;
            result.input=state.camera_relative?*waypoints_.SampleCamera(result.route,state.x,state.z,inputRight,state.camera_forward):
                *waypoints_.Sample(result.route,state.x,state.z,state.yaw);
            result.waypoint=waypoints_.Next(result.route);
            if (waypoints_.Finished(result.route)) { finished_=true; boundary_="waypoint_input_completed"; }
            else if (++route_frames_>12000u) { finished_=true; boundary_="waypoint_input_budget_reached"; }
        }
        result.finished=finished_; result.boundary=boundary_;
        return result;
    }
};
}
