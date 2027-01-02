#pragma once

#include <array>
#include "../../core/scene/interaction_hint.h"

namespace pal4::sdl_game {

struct TouchControlPoint {
    float x{}, y{};
    bool operator==(const TouchControlPoint&) const = default;
};
struct TouchControlsLayout {
    int width{}, height{};
    float stickRadius{}, buttonRadius{};
    std::array<TouchControlPoint, 4> buttonCenters{};
    bool externalButtons{};
    portable::InteractionHint hint{};
    bool operator==(const TouchControlsLayout&) const = default;
};
struct TouchControlsVisual {
    bool visible{}, stickActive{};
    TouchControlPoint stickCenter{}, stickKnob{};
    std::array<bool, 4> buttons{};
    bool combat{}, fieldJumpVisible{}, cycleTargetVisible{};
    bool operator==(const TouchControlsVisual&) const = default;
};

} // namespace pal4::sdl_game
