#pragma once
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_camera_provider.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace pal4::sdl_game {
struct CombatPointerGeometry {
    static std::optional<std::array<float, 2>> MapPointerToCanvas(
        int x, int y, int width, int height, int canvas_width = 800, int canvas_height = 600) {
        if (width <= 0 || height <= 0 || canvas_width <= 0 || canvas_height <= 0 ||
            canvas_width % 4 != 0 || canvas_height % 3 != 0 || canvas_width / 4 != canvas_height / 3)
            throw std::invalid_argument("Combat pointer requires a 4:3 canvas and valid viewport");
        const int unit = std::min(width / 4, height / 3);
        if (unit <= 0) return std::nullopt;
        const int viewport_width = unit * 4, viewport_height = unit * 3;
        const int left = (width - viewport_width) / 2, top = (height - viewport_height) / 2;
        if (x < left || y < top || x >= left + viewport_width || y >= top + viewport_height)
            return std::nullopt;
        return std::array<float, 2>{float(x - left) / viewport_width, float(y - top) / viewport_height};
    }
    // Rml documents use a centered 800x600 source space, while responsive
    // controls may extend into either side of a widescreen viewport.
    static std::optional<std::array<float, 2>> MapPointerToResponsiveCanvas(
        int x, int y, int width, int height) {
        if (width <= 0 || height <= 0) return std::nullopt;
        if (x < 0 || y < 0 || x >= width || y >= height) return std::nullopt;
        const float scale = std::min(width / 800.f, height / 600.f);
        const float left = (width - 800.f * scale) * .5f;
        const float top = (height - 600.f * scale) * .5f;
        return std::array<float, 2>{(x - left) / (800.f * scale),
                                    (y - top) / (600.f * scale)};
    }
    static portable::CombatPointerRayInput MakeRay(const portable::RenderCamera& camera,
                                                     std::array<float, 2> screen) {
        for (const float value : screen)
            if (!std::isfinite(value) || value < 0.f || value > 1.f)
                throw std::invalid_argument("Combat pointer is outside normalized canvas");
        if (!std::isfinite(camera.nearPlane) || !std::isfinite(camera.farPlane) || camera.nearPlane <= 0.f ||
            camera.farPlane <= camera.nearPlane || !std::isfinite(camera.viewWindow[0]) ||
            !std::isfinite(camera.viewWindow[1]) || camera.viewWindow[0] <= 0.f || camera.viewWindow[1] <= 0.f)
            throw std::invalid_argument("Combat pointer received an invalid camera projection");
        const float ndc_x = screen[0] * 2.f - 1.f, ndc_y = 1.f - screen[1] * 2.f;
        std::array<float, 3> direction{};
        float length_squared{};
        for (unsigned axis = 0; axis < 3; ++axis) {
            direction[axis] = camera.at[axis] - camera.right[axis] * (ndc_x * camera.viewWindow[0]) +
                              camera.up[axis] * (ndc_y * camera.viewWindow[1]);
            if (!std::isfinite(direction[axis]) || !std::isfinite(camera.eye[axis]))
                throw std::invalid_argument("Combat pointer camera basis is nonfinite");
            length_squared += direction[axis] * direction[axis];
        }
        if (!std::isfinite(length_squared) || length_squared <= 0.f)
            throw std::invalid_argument("Combat pointer camera ray is degenerate");
        const float inverse_length = 1.f / std::sqrt(length_squared);
        std::array<float, 3> start{}, end{};
        for (unsigned axis = 0; axis < 3; ++axis) {
            direction[axis] *= inverse_length;
            start[axis] = camera.eye[axis] + direction[axis] * camera.nearPlane;
            end[axis] = camera.eye[axis] + direction[axis] * camera.farPlane;
        }
        return {screen, start, end};
    }
};
}
