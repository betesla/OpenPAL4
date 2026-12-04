#pragma once
#include "core/characters/actor.h"
#include "core/characters/actor_dff_source.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {
// The renderer's verified HAnim matrices are clump-local.
inline Matrix CombatHookWorldTransform(const Actor& actor,std::span<const Matrix> pose,
                                       const Matrix& world,std::uint32_t frame){
    if(frame>=actor.frames.size() || pose.size()!=actor.frames.size())
        throw std::out_of_range("Combat hook frame outside actual actor pose");
    for(std::size_t i=0;i<world.size();++i){
        if(!std::isfinite(world[i]))throw std::logic_error("nonfinite Combat actor world matrix element "+std::to_string(i)+" hook frame "+std::to_string(frame));
        if(!std::isfinite(pose[frame][i]))throw std::logic_error("nonfinite Combat hook pose matrix element "+std::to_string(i)+" hook frame "+std::to_string(frame));
    }
    if(!actor.dff_source)return MultiplyActorMatrices(world,pose[frame]);
    const auto& hierarchy=actor.dff_source->hierarchy;
    if(std::find(hierarchy.begin(),hierarchy.end(),frame)==hierarchy.end())
        throw std::logic_error("Combat non-HAnim hook Frame LTM is not bound");
    return MultiplyActorMatrices(world,pose[frame]);
}
}
