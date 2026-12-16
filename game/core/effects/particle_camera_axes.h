#pragma once

#include "core/effects/render_device.h"

namespace pal4::portable {
// The RenderWare camera's right vector projects to screen left. PTank uses
// screen-right and screen-up in world space, before a backend's clip-space flip.
inline std::array<float,16> ParticleCameraAxes(const RenderCamera& camera) {
    std::array<float,16> axes{};
    for (unsigned i = 0; i < 3; ++i) {
        axes[i*4] = -camera.right[i];
        axes[i*4+1] = camera.up[i];
    }
    return axes;
}
}  // namespace pal4::portable
