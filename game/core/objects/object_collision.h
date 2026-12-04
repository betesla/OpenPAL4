#pragma once
#include "core/characters/actor.h"
#include "core/scene/world.h"
namespace pal4::portable {
struct ObjectCollisionAtomic {
    std::uint32_t frame{},flags{};
    std::vector<CollisionTriangle> triangles;
    // Immutable original local geometry/tree. Historical flattened transports
    // cannot provide this; never manufacture it from transformed triangles.
    std::shared_ptr<const CollisionAtomicSource> source{};
};
struct ObjectCollisionGeometry {std::vector<ObjectCollisionAtomic> atomics;};
ObjectCollisionGeometry ReadObjectCollision(std::istream& input);
void ValidateObjectCollision(const ObjectCollisionGeometry& geometry,const Actor& actor);
std::vector<CollisionTriangle> TransformObjectCollision(const ObjectCollisionAtomic& atomic,
    std::span<const Matrix> frames,const Matrix& model);
}
