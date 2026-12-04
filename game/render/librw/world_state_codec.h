#pragma once
#include "core/scene/bsp_world_source.h"
#include <bit>

namespace pal4::graphics::world_state {
// Serialize only immutable partition/layout inputs. These are identity checks,
// never a source for fabricated callbacks, spheres or traversal candidates.
inline std::vector<std::uint32_t> Layout(const portable::BspWorldSource& source){
    std::vector<std::uint32_t> words{source.format,source.materialCount,source.root.leaf?1u:0u,source.root.index,
        static_cast<std::uint32_t>(source.planes.size()),static_cast<std::uint32_t>(source.sectors.size())};
    const auto floats=[&](const auto& values){for(float value:values)words.push_back(std::bit_cast<std::uint32_t>(value));};
    floats(source.minimum);floats(source.maximum);floats(source.inverseOrigin);
    for(const auto& plane:source.planes){words.push_back(plane.type);floats(std::array{plane.value,plane.leftValue,plane.rightValue});
        for(auto child:plane.children){words.push_back(child.leaf?1u:0u);words.push_back(child.index);}}
    for(const auto& sector:source.sectors){words.push_back(sector.materialWindowBase);words.push_back(sector.firstDraw);words.push_back(sector.drawCount);floats(sector.minimum);floats(sector.maximum);}
    return words;
}
}
