#pragma once
#include "core/scene/scene_renderer.h"
#include <string_view>

namespace pal4::vulkan {
inline constexpr portable::SceneCulling EnvironmentLayerCulling(
    std::string_view world,std::string_view scene,std::string_view layer) noexcept {
    // *_clipNA.dff is a separate environment pass, not part of *_clip.dff.
    // Single sheets (Q01 curtain) and open shells (M08 altar) can expose
    // either winding. Keep the original topology and alpha/depth state.
    if(layer=="clipNA")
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
