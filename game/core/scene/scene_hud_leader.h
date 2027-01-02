#pragma once

#include <cstdint>

namespace pal4 {

// 478BBA: use the first other in-party player with priority zero.
// The original UI uses slot addresses, the portable roster uses pointers.
template<class Player, class Lookup, class Eligible>
Player SelectSceneHudLeader(Player current, Lookup lookup, Eligible eligible) {
    for (std::uint32_t index = 0; index < 4; ++index) {
        const auto candidate = lookup(index);
        if (candidate && eligible(candidate) && candidate != current)
            return candidate;
    }
    return current;
}

} // namespace pal4
