#pragma once
#include "core/scene/world.h"
namespace pal4::portable {
struct WorldSegmentIndex;
// Same spatial hierarchy for render-world and walkable-surface probes.
// The immutable snapshots carry no actor or renderer pointers.
struct SupportIndex {
    std::shared_ptr<const WorldSegmentIndex> visual,floor;
    static SupportIndex Build(const Scene&,const CollisionMesh&);
    bool probe(Point3 origin,bool followNavigation,float& y,Point3& normal,bool& fromVisual)const noexcept;
};
}
