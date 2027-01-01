#pragma once
namespace pal4::mods::camera_presentation {
// Presentation-only lease: do not mutate game-owned HUD state.
inline thread_local bool hideSceneHud{};
inline thread_local bool active{};
}
