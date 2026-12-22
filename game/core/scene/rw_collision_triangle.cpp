#include "core/scene/rw_collision_triangle.h"

namespace pal4::portable::rw_collision {
namespace {
using Vec = std::array<float, 3>;

Vec Difference(const Vec& a, const Vec& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
Vec Cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]};
}
float Dot(const Vec& a, const Vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
} // namespace

std::optional<float> LineTriangleFraction(const Vec& start, const Vec& end,
                                         const std::array<Vec, 3>& vertices) {
    // One-sided Möller–Trumbore. Keep the segment unnormalised: the caller
    // compares fractions in local/world coordinates, not distances.
    const auto direction = Difference(end, start);
    const auto ab = Difference(vertices[1], vertices[0]);
    const auto ac = Difference(vertices[2], vertices[0]);
    const auto p = Cross(direction, ac);
    const float determinant = Dot(ab, p);
    if (!(determinant > 1e-8f)) return {};

    // Use determinant-scaled barycentric/endpoint tolerances, including the
    // thin overlap at shared edges. Do not clamp an accepted endpoint hit.
    const float margin = determinant * 1e-5f;
    const float upper = determinant + margin;
    const auto offset = Difference(start, vertices[0]);
    const float u = Dot(offset, p);
    if (u < -margin || u > upper) return {};
    const auto q = Cross(offset, ab);
    const float v = Dot(direction, q);
    if (v < -margin || u + v > upper) return {};
    const float along = Dot(ac, q);
    if (!(along >= -margin && along <= upper)) return {};
    return along / determinant;
}
} // namespace pal4::portable::rw_collision
