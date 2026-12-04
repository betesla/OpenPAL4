#include "test_post_combat_route.h"

#include <cmath>

namespace pal4::sdl_game {
TestPostCombatRoute::TestPostCombatRoute(std::istream& points) : waypoints_(points) {}

void TestPostCombatRoute::ResetNavigationStall() noexcept {
    stalled_frames_ = 0u;
    stall_anchor_valid_ = false;
}

bool TestPostCombatRoute::ObserveNavigationStall(
    const PostCombatRouteObservation& observation, std::size_t waypoint) noexcept {
    if (!stall_anchor_valid_ || waypoint != stalled_waypoint_) {
        stalled_waypoint_ = waypoint;
        stall_anchor_x_ = observation.x;
        stall_anchor_z_ = observation.z;
        stalled_frames_ = 1u;
        stall_anchor_valid_ = true;
        return false;
    }

    const auto displacement = std::hypot(observation.x - stall_anchor_x_,
                                         observation.z - stall_anchor_z_);
    if (displacement > 1.0f) {
        stall_anchor_x_ = observation.x;
        stall_anchor_z_ = observation.z;
        stalled_frames_ = 1u;
        return false;
    }
    if (displacement < 1.0f) return ++stalled_frames_ >= 300u;

    stall_anchor_x_ = observation.x;
    stall_anchor_z_ = observation.z;
    stalled_frames_ = 0u;
    return false;
}

PostCombatRouteSample TestPostCombatRoute::Finish(const char* boundary, bool success) {
    finished_ = true;
    success_ = success;
    boundary_ = boundary;
    PostCombatRouteSample result;
    result.finished = true;
    result.success = success_;
    result.boundary = boundary_;
    result.waypoint = waypoints_.Next();
    return result;
}

PostCombatRouteSample TestPostCombatRoute::Sample(const PostCombatRouteObservation& o) {
    if (finished_) {
        PostCombatRouteSample result;
        result.finished = true;
        result.success = success_;
        result.boundary = boundary_;
        result.waypoint = waypoints_.Next();
        return result;
    }
    if (o.runtime_failed) return Finish("runtime_failure");
    if (++frame_ > 24000u) return Finish("total_budget_reached");
    if (!started_) {
        if (o.application_state != 1 || o.world != "M01" || o.combat_request_assigned)
            return Finish("invalid_initial_scene");
        started_ = true;
    }
    if (o.application_state == 1 && o.world == "Q01") saw_q01_ = true;
    if (saw_q01_ && o.application_state == 1 && o.world == "M01") returned_m01_ = true;
    if (returned_m01_ && (o.m01_func2004_active ||
        (o.combat_request_assigned && o.first_scripted_request)))
        return Finish("m01_return_and_func2004_or_first_scripted_request", true);
    if (o.combat_request_assigned) {
        // The ordinary maze route can meet another roaming monster. The
        // separate Combat input driver plays that actual battle; never steer
        // Scene or declare this story checkpoint complete during Combat.
        if (o.application_state == 3 && o.world == "M01" && o.random_combat_request) {
            ResetNavigationStall();
            if (++wait_frames_ > 6000u) return Finish("random_combat_wait_budget_reached");
            PostCombatRouteSample result;
            result.waypoint = waypoints_.Next();
            return result;
        }
        return Finish("unexpected_combat_request");
    }

    PostCombatRouteSample result;
    result.waypoint = waypoints_.Next();
    result.confirm_edge = (o.dialog_visible || o.tutorial_visible) && frame_ % 15u == 0u;
    // Once Q01 is observed, only confirmations are appropriate while the
    // original memory and return scripts control the transition.
    const bool ready = !saw_q01_ && o.application_state == 1 && o.world == "M01" &&
        o.controller_enabled && o.script_idle && !o.dialog_visible && !o.tutorial_visible;
    if (ready && !waypoints_.Finished()) {
        wait_frames_ = 0;
        if (++active_frames_ > 12000u) return Finish("navigation_budget_reached");
        result.input = waypoints_.Sample(o.x, o.z, o.yaw);
        result.waypoint = waypoints_.Next();
        if (!waypoints_.Finished() && ObserveNavigationStall(o, result.waypoint))
            return Finish("navigation_stalled");
        if (waypoints_.Finished()) ResetNavigationStall();
    } else if (!waypoints_.Finished() || saw_q01_) {
        ResetNavigationStall();
        if (++wait_frames_ > 6000u) return Finish("scene_or_control_wait_budget_reached");
    } else {
        ResetNavigationStall();
    }
    if (!saw_q01_ && waypoints_.Finished() && ++exhausted_frames_ > 600u)
        return Finish("waypoints_exhausted_without_q01");
    return result;
}
}
