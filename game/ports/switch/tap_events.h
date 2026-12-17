#pragma once
#include "touch_screen.h"
#include <SDL.h>

namespace pal4::switch_game {
// The game consumes ordinary pointer events. No SDL video window, synthetic
// gamepad, held buttons or Android touch overlay are involved.
class TapEvents {
    TouchScreen screen;
    std::optional<Tap> point;
    bool releasing{};
public:
    void poll() { point = screen.poll(); releasing = false; }
    bool pop(SDL_Event &event) {
        if (!point) return false;
        event = {};
        event.type = releasing ? SDL_MOUSEBUTTONUP : SDL_MOUSEBUTTONDOWN;
        event.button.which = SDL_TOUCH_MOUSEID;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.state = releasing ? SDL_RELEASED : SDL_PRESSED;
        event.button.clicks = 1;
        event.button.x = point->x;
        event.button.y = point->y;
        if (releasing) point.reset();
        releasing = true;
        return true;
    }
};
} // namespace pal4::switch_game
