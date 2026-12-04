#pragma once
#include <array>
#include <optional>

namespace pal4::portable::rw_collision {
// Vertices use SDK callback order, not the serialized DFF index order.
std::optional<float> LineTriangleFraction(const std::array<float,3>& start,
    const std::array<float,3>& end,const std::array<std::array<float,3>,3>& vertices);
}
