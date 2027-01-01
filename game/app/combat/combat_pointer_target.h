#pragma once
#include "core/scene/clump_collision.h"
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace pal4::sdl_game {
// All hits share the same world-space segment, so the smallest segment
// fraction is also the closest hit to the active camera. Stable ordering
// preserves the candidate list's tie behaviour.
template<class Valid,class Intersect>
std::optional<std::uint32_t> PickCombatPointerTarget(
    const std::vector<std::uint32_t>& candidates,Valid valid,Intersect intersect) {
    std::optional<std::uint32_t> selected;
    float closest=1.f;
    for(const auto actor:candidates){
        if(!valid(actor))continue;
        const auto hit=intersect(actor);
        if(!hit || !std::isfinite(hit->fraction) || hit->fraction<0.f || hit->fraction>1.f)continue;
        if(!selected || hit->fraction<closest){selected=actor;closest=hit->fraction;}
    }
    return selected;
}

// A direct hit always takes priority. On a desktop miss, keep the existing
// enemy selection without replaying the select event or choosing a new actor.
template<class Targets,class IsVisibleEnemy>
bool ConfirmCombatPointerTarget(Targets& targets,std::optional<std::uint32_t> hit,
                                bool allowEmptyClick,IsVisibleEnemy isVisibleEnemy) {
    if(hit)targets.Select(*hit);
    else {
        if(!allowEmptyClick)return false;
        const auto current=targets.CurrentTarget();
        if(!current || !targets.IsValidTarget(current) || !isVisibleEnemy(current))return false;
    }
    targets.Confirm();
    return true;
}
}
