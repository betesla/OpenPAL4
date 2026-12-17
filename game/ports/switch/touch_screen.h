#pragma once
#include "tap.h"
#include <switch.h>

namespace pal4::switch_game {
class TouchScreen {
    TapGesture gesture;
    u64 last{};
    bool initialized{};
public:
    TouchScreen() { hidInitializeTouchScreen(); }
    std::optional<Tap> poll() {
        // libnx returns newest first. Drain the history so a brief tap between
        // two frames is still seen, without replaying taps from the last page.
        HidTouchScreenState samples[17];
        auto n = hidGetTouchScreenStates(samples, 17);
        if (!n) return {};
        if (!initialized || samples[0].sampling_number < last) {
            initialized = true;
            gesture = {};
            n = 1;
            last = 0;
        }
        std::optional<Tap> result;
        while (n) {
            const auto &s = samples[--n];
            if (s.sampling_number <= last) continue;
            last = s.sampling_number;
            const auto &finger = s.touches[0];
            const auto tap = s.count == 1 ? gesture.sample(1, finger.finger_id, finger.x, finger.y)
                                          : gesture.sample(s.count);
            if (tap) result = tap;
        }
        return result;
    }
};
} // namespace pal4::switch_game
