#include "core/math/line2.h"
#include "core/math/collision_vector2_operations.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <float.h>
#include <iostream>

namespace {
void Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main() {
    unsigned saved{}, current{};
    _controlfp_s(&saved, 0, 0);
    _controlfp_s(&current, _PC_24, _MCW_PC);
    // Pair414 M19/2, player0 path node2. These are the real face's three
    // edge endpoints and original cached normals, not an epsilon fixture.
    constexpr std::array<std::array<unsigned, 6>, 3> edges{{
        {0x43bfa64c, 0x448d5802, 0x43c2aae2, 0x4499dcee, 0x3f7f8951, 0xbd76669a},
        {0x43c2aae2, 0x4499dcee, 0x43c76aec, 0x4499165a, 0xbf0bff90, 0xbf5653f6},
        {0x43c76aec, 0x4499165a, 0x43bfa64c, 0x448d5802, 0xbf7c91dd, 0x3e2711a4}}};
    for (const auto& edge : edges) {
        pal4::D3dLine2State line{};
        pal4::D3dLine2::SetEndpoints(line,
            {std::bit_cast<float>(edge[0]), std::bit_cast<float>(edge[1])},
            {std::bit_cast<float>(edge[2]), std::bit_cast<float>(edge[3])});
        const auto& normal = pal4::D3dLine2::Normal(line);
        Check(std::bit_cast<unsigned>(normal.x) == edge[4] &&
              std::bit_cast<unsigned>(normal.z) == edge[5],
              "Captured M19 edge normal differs from original PC24");
    }
    // x87 PC24 limits the significand, not the exponent to float's range.
    // A float-intermediate workaround would overflow this finite magnitude.
    const pal4::D3dTriangleVector2 large{1.0e30f, 1.0e30f};
    Check(std::isfinite(pal4::D3dVector2Operations::Length(large)),
          "PC24 length must retain the x87 exponent range");
    _controlfp_s(&current, _PC_53, _MCW_PC);
    Check(std::fabs(pal4::D3dVector2Operations::Length({3.f, 4.f}) - 5.) < 1.e-12,
          "Caller PC53 mode remains usable");
    _controlfp_s(&current, 0, 0);
    Check((current & _MCW_PC) == _PC_53, "Vector operations changed caller precision");
    _controlfp_s(&current, saved, _MCW_PC);
}
