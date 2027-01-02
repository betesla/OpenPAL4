#pragma once
#include "present_log.h"
#include <cstdint>
#include <switch.h>

namespace pal4::switch_game::bench {
// Compare the GPU counter and the host timer over the same long sample.
// A read happens a frame or two late; single-frame deltas do not calibrate
// the clock. Only used by the profiled private player.
struct QueryClock {
    std::uint64_t firstCpu{}, lastCpu{}, firstGpu{}, lastGpu{};
    unsigned bits{};
    float period{};
    void Observe(std::uint64_t tick, unsigned validBits) noexcept {
        lastCpu = armGetSystemTick();
        lastGpu = tick;
        if (!firstCpu) {
            firstCpu = lastCpu;
            firstGpu = tick;
            bits = validBits;
        }
    }
};
inline QueryClock clockSample;
// No SD I/O on the present path. Only the post-join log is authoritative.
inline PresentLog<65536> presented;
inline void Presented() noexcept {
    presented.Append(armGetSystemTick());
}
} // namespace pal4::switch_game::bench
