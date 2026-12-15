#pragma once

#include <array>

namespace pal4::vulkan::landscape {
// World-space horizontal components of the direction toward the sun.
// The shader reconstructs the positive vertical component for all passes.
struct Lighting {
    std::array<float, 2> sunXY{-.483f, .343f};
    bool liveBounce = true;
};
}
