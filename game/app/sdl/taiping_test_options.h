#pragma once
namespace pal4::sdl_game {
// This only grants the speed-test exception; the parser still validates the
// save root, hidden window and remaining route arguments independently.
constexpr bool TaipingSpeedTestAllowed(bool hidden,bool has_waypoints) noexcept {
    return hidden && has_waypoints;
}
}
