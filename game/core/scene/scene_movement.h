#pragma once
#include "core/scene/world.h"
#include "core/scene/scene_collision.h"
#include <memory>
#include <functional>
namespace pal4::portable {
class MovementSecondaryHelpers;
struct ObjectCollisionGeometry;
class SceneMovement {
public:
    // Borrows immutable geometry owned by the current arena; recreate on scene change.
    explicit SceneMovement(std::span<const CollisionTriangle> primary,std::span<const CollisionTriangle> secondary={},
                           SceneCollision::Event secondary_event={});
    ~SceneMovement();
    SceneMovement(const SceneMovement&)=delete;
    SceneMovement& operator=(const SceneMovement&)=delete;
    bool SelectAndUpdate(Point3 position,float above,float below);
    bool CheckActive(Point3 position,float above,float below);
    bool CheckAndAdjust(Point3& position,float above,float below);
    void SuppressWallStage(bool suppress);
    void ResolvePlayerCollision(SceneCollision&,std::array<float,4>& upper,std::array<float,4>& lower,
                                Point3& displacement,std::uint32_t actor,bool include_wall_stage=true) const;
    SceneCollision& SecondaryCollision();
    std::optional<FloorHit> ProbeFloor(Point3 position,float above,float below);
    std::optional<FloorHit> SweepFloor(Point3 start,Point3 finish);
    // Monster behavior calls the primary composite directly. Does not switch
    // the active player movement child or overwrite its last probe result.
    bool CheckPrimaryAndAdjust(Point3& position,float above,float below);
    // Borrow the scene's actual LocalFloat helper collection. Bind/unbind at
    // a primary-child boundary; the collection outlives this binding.
    void BindSecondaryHelpers(MovementSecondaryHelpers&);
    void UnbindSecondaryHelpers();
    unsigned ActiveChild() const;
    std::optional<FloorHit> LastHit() const;
    // Resolve the selected child's actual floor material, including the
    // stored Atomic/triangle when the secondary child selected a LocalFloat.
    std::optional<CollisionTriangle> ResolveFloorTriangle(unsigned child,const FloorHit&,
        const std::function<const ObjectCollisionGeometry*(std::uint32_t)>&) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
