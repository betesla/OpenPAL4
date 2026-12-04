#pragma once
#include "core/characters/actor.h"
namespace pal4::portable {
// Numeric static-Clump description, independent of native object addresses.
// Each Atomic has a world-frame snapshot, in original prepend traversal order.
// Geometry/material IDs preserve aliases by identity, not by equal values.
struct ClumpDistanceSource {
    std::vector<Matrix> world_frames;
    std::vector<std::uint32_t> world_frame_flags;
    std::vector<ActorAtomicSphere> atomic_spheres;
    ActorRenderBindings bindings;
};
}
