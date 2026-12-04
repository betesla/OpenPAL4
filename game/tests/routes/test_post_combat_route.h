#pragma once

#include "../../app/sdl/mainline_waypoint_input.h"
#include <cstdint>
#include <istream>
#include <string>

namespace pal4::sdl_game {

// Populate from live owners after the caller has verified the first random
// victory and its actual M01 Scene return. Evidence flags are observations,
// never commands to the script or scene owners.
struct PostCombatRouteObservation {
    std::string world;
    int application_state{};
    float x{}, z{}, yaw{};
    bool controller_enabled{}, script_idle{}, dialog_visible{}, tutorial_visible{};
    bool runtime_failed{}, combat_request_assigned{};
    bool m01_func2004_active{}, first_scripted_request{};
    bool random_combat_request{};
};

struct PostCombatRouteSample {
    pal4::graphics::test::MainlineInput input{};
    bool confirm_edge{}, finished{}, success{};
    std::string boundary;
    std::size_t waypoint{};
};

class TestPostCombatRoute {
    pal4::graphics::test::MainlineWaypointInput waypoints_;
    std::uint32_t frame_{}, active_frames_{}, wait_frames_{}, exhausted_frames_{};
    std::uint32_t stalled_frames_{};
    std::size_t stalled_waypoint_{};
    float stall_anchor_x_{}, stall_anchor_z_{};
    bool started_{}, saw_q01_{}, returned_m01_{}, finished_{}, success_{};
    bool stall_anchor_valid_{};
    std::string boundary_;
    PostCombatRouteSample Finish(const char* boundary, bool success = false);
    void ResetNavigationStall() noexcept;
    bool ObserveNavigationStall(const PostCombatRouteObservation& observation,
                                std::size_t waypoint) noexcept;
public:
    explicit TestPostCombatRoute(std::istream& points);
    PostCombatRouteSample Sample(const PostCombatRouteObservation& observation);
};
}
