#pragma once

#include "core/effects/render_device.h"

#include <array>
#include <cmath>
#include <optional>

namespace pal4::sdl_game {

// Use the Vulkan frame projection here. The legacy UI effect projection
// has a second ViewWindowX scale intended for original floating text.
inline std::optional<std::array<float, 2>> ProjectCombatContact(
    const portable::RenderCamera& camera, const std::array<float, 3>& world, int width, int height) {
    const auto dot = [&](const std::array<float, 3>& axis) {
        return (world[0] - camera.eye[0]) * axis[0] + (world[1] - camera.eye[1]) * axis[1] +
               (world[2] - camera.eye[2]) * axis[2];
    };
    const float depth = dot(camera.at);
    if (depth < camera.nearPlane || depth > camera.farPlane) return std::nullopt;
    const float denominator = camera.projection == portable::RenderProjection::perspective ? depth : 1.f;
    const std::array<float, 2> point{
        (.5f - dot(camera.right) / (2.f * camera.viewWindow[0] * denominator)) * width,
        (.5f - dot(camera.up) / (2.f * camera.viewWindow[1] * denominator)) * height};
    if (!std::isfinite(point[0]) || !std::isfinite(point[1])) return std::nullopt;
    return point;
}

inline std::optional<float> CombatContactDistance(const portable::RenderCamera& camera,
    std::array<float, 3> base, float bottom, float top, float radius,
    int x, int y, int width, int height, float padding) {
    auto lower = base, upper = base, side = base;
    lower[1] += bottom;
    upper[1] += top;
    base[1] += (bottom + top) * .5f;
    for (std::size_t axis = 0; axis < side.size(); ++axis)
        side[axis] = base[axis] + camera.right[axis] * radius;
    const auto low = ProjectCombatContact(camera, lower, width, height);
    const auto high = ProjectCombatContact(camera, upper, width, height);
    const auto center = ProjectCombatContact(camera, base, width, height);
    const auto edge = ProjectCombatContact(camera, side, width, height);
    if (!low || !high || !center || !edge) return std::nullopt;
    const float halfWidth = std::abs((*edge)[0] - (*center)[0]) + padding;
    const float halfHeight = std::abs((*low)[1] - (*high)[1]) * .5f + padding;
    const float dx = x - (*center)[0], dy = y - (*center)[1];
    if (std::abs(dx) > halfWidth || std::abs(dy) > halfHeight) return std::nullopt;
    return dx * dx + dy * dy;
}

} // namespace pal4::sdl_game
