#pragma once
#include "core/characters/actor.h"
#include <functional>
#include <span>

namespace pal4::portable {
// Synchronous original Atomic callback boundary. Numeric getters are lazy:
// disabled distance optimization must not synchronize an unused native Frame.
// The caller must not retain this view or its getters beyond the callback.
// No native library/platform handles cross the game/render boundary.
struct ActorAtomicContext {
    std::size_t atomic{};
    std::function<Matrix()> world_matrix;
    std::function<std::array<float,3>()> camera_position;
};
using ActorAtomicAppearance=std::function<std::span<const DrawAppearance>(const ActorAtomicContext&)>;
}
