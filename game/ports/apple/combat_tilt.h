#pragma once

#include <cmath>
#include <numbers>

namespace pal4::sdl_game {
// Match Android CombatTiltGesture. Positive input lowers the left edge.
// Times are monotonic seconds from the sensor, never wall-clock time.
class CombatTilt {
    double last_{}, next_{}, roll_{};
    double x0_{}, y0_{}, z0_{}, w0_{};
    double trigger_;
    bool reversed_;
    int latchedSide_{};

    int Step(double time, double radians) {
        constexpr double epsilon = 1e-6;
        if (std::abs(radians) <= trigger_ * .4 + epsilon) {
            latchedSide_ = 0;
            return 0;
        }
        // A reversal can cross the entire centre band between samples.
        const int side = radians > 0 ? 1 : -1;
        if (latchedSide_ == side || time < next_ || std::abs(radians) + epsilon < trigger_) return 0;
        latchedSide_ = side;
        next_ = time + .220;
        return reversed_ ? -side : side;
    }
public:
    CombatTilt(int degrees = 10, bool reversed = false)
        : trigger_((degrees >= 4 && degrees <= 20 ? degrees : 10) * std::numbers::pi / 180),
          reversed_(reversed) {}
    void Reset() {
        last_ = next_ = roll_ = 0;
        latchedSide_ = 0;
    }
    int Rotation(double time, double x, double y, double z, double w, int axis) {
        const double norm = x*x + y*y + z*z + w*w;
        if (!(norm > .9 && norm < 1.1) || !(time > last_)) return 0;
        if (!last_) {
            x0_ = x; y0_ = y; z0_ = z; w0_ = w;
            last_ = time;
            return 0;
        }
        last_ = time;
        // Landscape screen vertical is device ±X. Keep the reference across
        // missed samples so returning to centre never becomes an opposite step.
        const double twist = axis * (w0_*x - x0_*w - y0_*z + z0_*y);
        const double scalar = w0_*w + x0_*x + y0_*y + z0_*z;
        return std::abs(scalar) < .5 ? 0 : Step(time, 2 * std::atan(twist / scalar));
    }
    int Gyro(double time, double rate) {
        if (!std::isfinite(rate) || !(time > last_)) return 0;
        if (!last_ || time - last_ > .250) {
            // Do not integrate a gap, or lose the held angle and latch.
            last_ = time;
            return 0;
        }
        if (std::abs(rate) > .025) roll_ += rate * (time - last_);
        last_ = time;
        return Step(time, roll_);
    }
};
}
