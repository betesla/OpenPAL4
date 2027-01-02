#pragma once
#include "core/scene/world.h"
#include <functional>
#include <memory>
#include <optional>
namespace pal4::portable {
enum class CollisionGroup {intri,wall,object};
struct CollisionObjectProperties {
    std::uint32_t mode{1},owner{},callback{};
    bool hard_block{},proximity{},plugin{},patch{},hierarchy{};
    // A one-way solid may be left along this world-space direction.
    std::optional<Point3> exit_direction{};
    bool operator==(const CollisionObjectProperties&) const=default;
};
// 拥有世界坐标三角形；原链表和回调只读数值句柄，不保存平台地址。
class SceneCollision {
public:
    using Event=std::function<void(std::uint32_t callback,bool entering,std::uint32_t previous)>;
    explicit SceneCollision(Event event={});
    ~SceneCollision();
    SceneCollision(const SceneCollision&)=delete;
    SceneCollision& operator=(const SceneCollision&)=delete;
    std::uint32_t Add(CollisionGroup group,std::span<const CollisionTriangle> triangles,CollisionObjectProperties properties={},std::function<bool()> eligibility={});
    // Even a cached transform must respect the live traversal/handle guard.
    void RequireReplaceable(std::uint32_t object) const;
    void Replace(std::uint32_t object,std::span<const CollisionTriangle> triangles);
    // The builder captures a fixed pose, valid until replacement/removal.
    // Installation validates without invoking it; a rejected replacement
    // leaves the previous builder in place. Snapshots materialize a copy.
    // A conservative world box can reject queries without building its mesh.
    using MeshBuilder=std::function<std::vector<CollisionTriangle>()>;
    void ReplaceDeferred(std::uint32_t object,const std::array<Point3,2>& bounds,MeshBuilder builder);
    void Remove(std::uint32_t object);
    void Resolve(std::array<float,4>& upper,std::array<float,4>& lower,Point3& displacement,
                 std::uint32_t excluded_owner=0,bool include_wall_stage=true);
    void InterruptEventTraversal();
    void WriteReport(std::ostream& output) const;
    // Freeze registrations and eligibility for an isolated diagnostic query.
    // The returned owner consumes events locally and cannot mutate this owner.
    // Group mask bits: intri=1, wall=2, object=4.
    std::unique_ptr<SceneCollision> SnapshotForDiagnostic(unsigned group_mask=7u) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
