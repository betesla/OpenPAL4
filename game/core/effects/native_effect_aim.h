#pragma once
#include "core/scene/clump_object_aim.h"
#include "core/effects/effect_object_aim_facet.h"
#include "core/effects/effect_object_transform_facets.h"

namespace pal4 {
std::array<float,3> UpdateNativeFrameRotation(std::uint32_t frame,
                                            const std::array<float,3>& delta);
// Compose shared Clump/EffectObject aim and frame rotation with public RenderWare APIs.
void UpdateNativeClumpAim(ClumpObjectState&,std::uint32_t frame,
                         IClumpObjectTransformRuntime&);
void UpdateNativeEffectAim(EffectObjectState&,std::uint32_t frame,
                          IEffectObjectTransformFacetRuntime&);
}
