#include "core/scene/rw_collision_triangle.h"
#include <rtintsec.h>

namespace pal4::portable::rw_collision {
// Only the public scalar macro is consumed, never SDK object/pointer layouts.
static_assert(sizeof(RwReal)==4 && sizeof(RwV3d)==12 && sizeof(RwInt32)==4);
std::optional<float> LineTriangleFraction(const std::array<float,3>& start,
    const std::array<float,3>& end,const std::array<std::array<float,3>,3>& vertices) {
    const RwV3d origin{start[0],start[1],start[2]},finish{end[0],end[1],end[2]};
    const RwV3d a{vertices[0][0],vertices[0][1],vertices[0][2]},
        b{vertices[1][0],vertices[1][1],vertices[1][2]},
        c{vertices[2][0],vertices[2][1],vertices[2][2]};
    RwV3d delta;
    RwV3dSubMacro(&delta,&finish,&origin);
    RwBool hit;RwReal fraction{};
    RtIntersectionLineTriangleMacro(hit,&origin,&delta,&a,&b,&c,&fraction);
    if(!hit)return {};
    return fraction;
}
}
