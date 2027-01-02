#include "../combat_tilt.h"
#include <cassert>
#include <initializer_list>
#include <limits>

// Mirror Android's CombatTiltGestureContract for Core Motion attitude,
// gyro-only devices and SDL controller samples.
int main() {
    using pal4::sdl_game::CombatTilt;
    constexpr double degree = std::numbers::pi / 180;
    for (bool reverse : {false, true}) {
        const int direction = reverse ? -1 : 1;
        for (int threshold = 3; threshold <= 21; ++threshold) {
            const int degrees = threshold < 4 || threshold > 20 ? 10 : threshold;
            CombatTilt tilt(threshold, reverse);
            for (int axis : {-1, 1}) for (double neutral : {0., 90., -90., 173.}) {
                tilt.Reset();
                double time = 1;
                auto sample = [&](double offset, int sign = 1) {
                    const double half = (neutral + axis * offset) * degree / 2;
                    return tilt.Rotation(time += .02, sign * std::sin(half), 0, 0, sign * std::cos(half), axis);
                };
                assert(sample(0) == 0 && sample(degrees - .1) == 0);
                assert(sample(degrees, -1) == direction);
                time += .5;
                assert(sample(degrees + 1) == 0 && sample(degrees * .5) == 0);
                assert(sample(degrees) == 0);
                assert(sample(degrees * .4) == 0 && sample(-degrees) == -direction);
                assert(sample(0) == 0 && sample(degrees) == 0); // debounce
                time += .3;
                assert(sample(degrees) == direction);
                time += .3;
                assert(sample(-degrees) == -direction); // no centre sample
            }
            tilt.Reset();
            const double rate = degrees * degree * 10;
            assert(tilt.Gyro(1, 0) == 0 && tilt.Gyro(1.1, rate) == direction);
            assert(tilt.Gyro(1.6, rate) == 0);
            assert(tilt.Gyro(1.7, -rate) == 0 && tilt.Gyro(1.8, -rate) == -direction);
        }
    }
    CombatTilt tilt;
    assert(tilt.Rotation(1, 0, 0, 0, 1, 1) == 0);
    assert(tilt.Rotation(1.02, 0, 0, .5, .866, 1) == 0);
    assert(tilt.Rotation(1.04, 0, .5, 0, .866, 1) == 0);
    assert(tilt.Rotation(1.06, std::numeric_limits<double>::quiet_NaN(), 0, 0, 0, 1) == 0);
    assert(tilt.Rotation(1.02, .5, 0, 0, .866, 1) == 0);
    tilt.Reset();
    // Pitched neutral grip followed by a local +10° twist.
    assert(tilt.Rotation(1, 0, .38268343, 0, .92387953, 1) == 0);
    assert(tilt.Rotation(1.02, .08052141, .38122721, -.03335306, .92036389, 1) == 1);
    tilt.Reset();
    for (int i = 1; i <= 100; ++i) assert(tilt.Gyro(i * .02, .02) == 0);
    assert(tilt.Gyro(2.1, 2.5) == 1);
}
