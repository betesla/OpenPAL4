#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace pal4::vulkan {
// Small DFF parts often carry the character's entire skeleton. Use the very
// same nonzero influences as the skin loop, not a potentially stale usedBones
// table. For dense meshes a linear palette walk is cheaper than a second pass.
template<class Visit>
void VisitUsedSkinBones(std::size_t bones, std::size_t vertices,
                        const std::uint8_t* indices, const float* weights, Visit visit) {
    std::array<bool,256> seen{};
    for (std::size_t slot=0; slot<vertices*4; ++slot) {
        if (weights[slot]==0) continue;
        const auto bone=indices[slot];
        // Leave malformed influences to the original vertex-order validation.
        if (bone>=bones || seen[bone]) continue;
        seen[bone]=true;
        visit(bone);
    }
}
template<class Visit>
void VisitSkinPalette(std::size_t bones, std::size_t vertices,
                      const std::uint8_t* indices, const float* weights, Visit visit) {
    if (bones < 8 || vertices > bones || !indices || !weights) {
        for (std::size_t i=0; i<bones; ++i) visit(i);
        return;
    }
    VisitUsedSkinBones(bones,vertices,indices,weights,visit);
}
}
