#pragma once
#include "core/scene/scene_renderer.h"
#include <string_view>

namespace pal4::vulkan {
inline constexpr portable::SceneCulling EnvironmentLayerCulling(
    std::string_view world,std::string_view scene,std::string_view layer) noexcept {
    // M08/1 clipNA contains the open-bottom altar cloths and hanging
    // fabric. Culling the exterior leaves only the far skirt visible.
    if(world=="M08" && scene=="1" && layer=="clipNA")
        return portable::SceneCulling::none;
    // These authored water clumps include upward surfaces rejected by
    // world culling. Q06 and Q08 also mix windings within a single layer,
    // so reversing the winding would hide other parts of the same water.
    if(layer=="water" && (
        ((world=="M02" || world=="M16") && scene=="1") ||
        (world=="Q06" && (scene=="Q06Q" || scene=="Q06QY")) ||
        (world=="Q08" && scene=="Q08")))
        return portable::SceneCulling::none;
    return portable::SceneCulling::clockwise;
}
}
