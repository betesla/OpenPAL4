#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace pal4::portable {
struct GeometryAlphaMaterial {
    std::uint32_t rgba{0xffffffffu};
    // No value means no texture. Otherwise this is the prepared original
    // image/raster alpha classification, independent of the GPU storage format.
    std::optional<bool> texture_alpha;
};
// All original vertices and material slots, including unused/aliased slots.
// Uses shared game8449 classification; not a per-frame blend decision.
bool OriginalGeometryHasAlpha(std::uint32_t geometry_flags,
    std::span<const std::uint32_t> vertex_rgba,
    std::span<const GeometryAlphaMaterial> materials);
}
