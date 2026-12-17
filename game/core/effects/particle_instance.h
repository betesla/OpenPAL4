#pragma once
#include <array>
#include <cstdint>

namespace pal4::portable {
// One PTank sprite, in original stream order. Half axes include size and
// clockwise rotation. UV bounds preserve reversed / animated atlas ranges.
struct ParticleInstance {
    std::array<float,3> center,halfRight,halfUp;
    std::array<float,4> uv;
    std::array<std::uint8_t,4> color;
};
static_assert(sizeof(ParticleInstance)==56);
}
