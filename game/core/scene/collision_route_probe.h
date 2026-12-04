#pragma once
#include "core/scene/scene_movement.h"
#include "core/scene/scene_collision.h"
#include <vector>
namespace pal4::portable {
struct CollisionRouteProbeOptions {
    Point3 start{},goal{};
    float grid_step{20},step_limit{5},height{},radius{};
    unsigned grid_radius{16},max_nodes{2048};
    std::uint32_t excluded_owner{};
    SceneCollision* wall_only{};SceneCollision* object_only{};
};
struct CollisionRouteProbeResult {
    bool found{};unsigned tested_edges{},visited_nodes{};
    float nearest_distance{};Point3 nearest_point{};
    unsigned missing_ground{},blocked_wall{},blocked_object{},blocked_other{};
    std::vector<Point3> points;
};
enum class CollisionSegmentFailure {none,missing_ground,wall,object,wall_and_object,other};
struct CollisionSegmentResult {Point3 reached{};CollisionSegmentFailure failure{CollisionSegmentFailure::none};unsigned completed_steps{};};
// Both movement and collision owners must be isolated from live game state.
CollisionSegmentResult ValidateCollisionSegment(SceneMovement&,SceneCollision&,Point3 from,Point3 target,const CollisionRouteProbeOptions&);
// collision must be an isolated, fully registered copy: Resolve invokes event
// callbacks and changes collision query state. Never pass the live owner.
CollisionRouteProbeResult ProbeCollisionRoute(SceneMovement&,SceneCollision&,const CollisionRouteProbeOptions&);
}
