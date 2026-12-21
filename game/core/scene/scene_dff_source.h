#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pal4::portable {
struct SceneDffTexture { std::string name; std::uint32_t texture{}; std::string mask; };
struct SceneDffDraw { std::uint32_t atomic{}, material_slot{}; };
// Immutable original environment stream and appearance identities. Atomic IDs
// use stream order; original prepend traversal is a separate render operation.
// No librw pointer, GPU enum or platform handle crosses this resource boundary.
struct SceneDffSource {
    std::vector<std::uint8_t> bytes;
    std::vector<SceneDffTexture> textures;
    std::vector<SceneDffDraw> draws;
    // Stream Atomic ordinals for unattached Patch control meshes, never draw slots.
    std::vector<std::uint32_t> unattached_patch_atomics;
    std::uint32_t atomic_count{};
    bool alpha_queue{true}; // original trans/clip/clipNA; water/sky are direct
    std::string original_member; // empty for memory-only clumps
};
}
