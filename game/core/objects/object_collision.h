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
using ObjectCollisionBounds=std::array<Point3,2>;
ObjectCollisionBounds LocalCollisionBounds(const ObjectCollisionAtomic& atomic);
ObjectCollisionBounds TransformCollisionBounds(ObjectCollisionBounds local,const Matrix& frame,const Matrix& model);
std::vector<CollisionTriangle> TransformCollisionPose(const ObjectCollisionAtomic& atomic,
    const Matrix& frame,const Matrix& model);
std::vector<CollisionTriangle> TransformObjectCollision(const ObjectCollisionAtomic& atomic,
    std::span<const Matrix> frames,const Matrix& model);
// Reuse caller-owned scratch. Never pass the source triangles as output.
void TransformObjectCollisionInto(const ObjectCollisionAtomic& atomic,
    std::span<const Matrix> frames,const Matrix& model,std::vector<CollisionTriangle>& output);
}
