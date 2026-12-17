#pragma once
#include "core/characters/actor.h"
#include "core/scene/world.h"

namespace pal4::vulkan {
// EquipmentModelPreview and PropertyWindowModelPreview set a fixed base
// transform, then rotate around the item's local Y axis (RW PRECONCAT).
// Folding spin into the base Euler angles makes the model wobble instead.
inline portable::Matrix ItemPreviewPose(float angle,portable::Point3 scale){
    auto base=portable::InstanceMatrix({-59.669998f,349.85999f,298.26001f},{30.f,10.f,0.f});
    for(unsigned axis=0;axis<3;++axis)
        for(unsigned row=0;row<3;++row)base[4*axis+row]*=scale[axis];
    return portable::MultiplyActorMatrices(base,portable::InstanceMatrix({},angle));
}
}
