#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>
#include <span>
#include <memory>
#include "core/scene/rw_collision_compat.h"

namespace pal4::portable {
using Point3=std::array<float,3>;
struct CollisionSourceTriangle {
    // SDK semantic v0/v1/v2 order, independent of the legacy flattened order.
    std::array<std::uint16_t,3> vertices{};
    std::uint16_t material{};
};
struct CollisionGeometrySource {
    std::vector<Point3> local_vertices;
    std::vector<CollisionSourceTriangle> triangles;
    std::optional<rw_collision::Tree> tree;
    std::array<float,4> local_sphere{};
    std::uint32_t flags{},morph_target_count{};
};
struct CollisionAtomicSource {
    std::shared_ptr<const CollisionGeometrySource> geometry;
    std::array<float,16> local_to_world{};
    std::uint32_t stream_atomic{},atomic_count{},flags{};
    // Stream provenance only: SDK FrameListStreamRead ignores this field.
    // It is not the runtime RenderWare LTM matrix flags.
    std::uint32_t frame_stream_flags{};
};
struct CollisionTriangle {
    std::array<Point3,3> points;
    std::uint32_t atomic{},material{},triangle{};
    // v1 caches did not retain attributes. v2 explicitly represents absence.
    bool attributes_known{};
    std::optional<std::array<std::uint32_t,3>> rgba;
    // Only original in-memory DFF loading supplies this immutable owner.
    // Synthetic geometry and historical flattened caches leave it absent.
    std::shared_ptr<const CollisionAtomicSource> source;
};
struct CollisionMesh { std::vector<CollisionTriangle> floor,wall; };
struct FloorHit { Point3 position; std::uint32_t triangle; };
CollisionMesh ReadCollision(std::istream& stream);
std::optional<FloorHit> FindFloor(const CollisionMesh& mesh,Point3 position,float above,float below);
// Original downward segment probe: choose the first surface from the top.
std::optional<FloorHit> FindFloorFromAbove(std::span<const CollisionTriangle> triangles,Point3 position,float above,float below);
std::optional<FloorHit> ClosestFloorSegment(std::span<const CollisionTriangle> triangles,Point3 from,Point3 to);
bool SegmentBlocked(const CollisionMesh& mesh,Point3 from,Point3 to);
struct Scene;
// 原人物前视碰撞使用渲染世界几何，不能用wall.dff替代。
void BuildWorldSegmentIndex(Scene& world);
bool WorldSegmentBlocked(const Scene& world,Point3 from,Point3 to);
struct LevelDefinition {
    std::string world,actor;
    Point3 position;
    float yaw;
};
LevelDefinition ReadLevel(std::istream& stream);
std::array<float,16> InstanceMatrix(Point3 position,float yaw_degrees);
std::array<float,16> InstanceMatrix(Point3 position,Point3 rotation);
}  // namespace pal4::portable
