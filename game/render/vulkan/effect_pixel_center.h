#pragma once

#include <array>
#include <cstdint>

namespace pal4::vulkan {
// D3D9 samples integral pixel centers. Convert the projected position once,
// consistently for effect geometry, clumps and their detached afterimages.
inline void ApplyEffectPixelCenter(std::array<float,16>& mvp,
                                   std::uint32_t width, std::uint32_t height) {
    if (!width || !height) return;
    for (unsigned c=0;c<4;++c) {
        mvp[c*4] += mvp[c*4+3]/float(width);
        mvp[c*4+1] += mvp[c*4+3]/float(height);
    }
}
} // namespace pal4::vulkan
