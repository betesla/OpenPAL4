#pragma once

#include "pad_replay.h"
#include <cmath>
#include <ostream>

namespace pal4::switch_game::bench {
// Fixed, real-time input for comparing the same save with a moving camera.
// Hooked up by the QA host only. Does not move a character or touch system HID.
class CameraSweep {
    PadReplay replay_;
    float previousX_{}, previousZ_{};
    double positive_{}, negative_{};
    unsigned rightFrames_{}, leftFrames_{};
    bool haveHeading_{}, completed_{};
    bool screening_{};
public:
    void Start(bool screening=false) {
        screening_=screening;
        std::istringstream script(screening ?
            "WAIT 1000\nSTICK RIGHT 32767 0\nWAIT 2000\n"
            "STICK RIGHT -32767 0\nWAIT 4000\nRELEASE_ALL\n" :
            "WAIT 4000\nSTICK RIGHT 18000 0\nWAIT 4000\n"
            "STICK RIGHT -18000 0\nWAIT 8000\n"
            "STICK RIGHT 18000 0\nWAIT 4000\nRELEASE_ALL\n");
        replay_.Start(script, 0, screening ? 8000 : 24000);
        replay_.Step(0);
    }
    void Step(std::uint64_t elapsedMs) {
        if (!replay_.Running()) return;
        if (!replay_.Step(elapsedMs))
            completed_ = screening_ ? elapsedMs >= 7000 && elapsedMs < 8000
                                    : elapsedMs >= 20000 && elapsedMs < 24000;
    }
    float Axis() const noexcept { return float(replay_.State().rx) / 32767.f; }
    // Observe the rendered camera, not the requested yaw. A blocked input
    // context must never turn into a passing stationary benchmark.
    void Observe(const std::array<float,3>& forward,bool controlled=true) noexcept {
        // Don't credit a scripted camera change or the jump back to the player.
        if (!controlled) { haveHeading_=false; return; }
        const auto x = forward[0], z = forward[2];
        const auto axis = replay_.State().rx;
        if (haveHeading_ && axis != 0) {
            const double yaw = std::atan2(x * previousZ_ - z * previousX_,
                                          x * previousX_ + z * previousZ_);
            if (axis > 0) { positive_ += yaw; ++rightFrames_; }
            else { negative_ += yaw; ++leftFrames_; }
        }
        previousX_ = x; previousZ_ = z; haveHeading_ = true;
    }
    bool Verify(std::ostream& output) const {
        output << "camera_sweep right_frames=" << rightFrames_ << " left_frames=" << leftFrames_
               << " right_rad=" << positive_ << " left_rad=" << negative_ << '\n';
        return completed_ && rightFrames_ > 1 && leftFrames_ > 1 &&
               std::abs(positive_) > .25 && std::abs(negative_) > .25 && positive_ * negative_ < 0;
    }
};
// The host and gameplay loop both run on the SDL thread, one trial per process.
inline CameraSweep* activeSweep{};
} // namespace pal4::switch_game::bench
