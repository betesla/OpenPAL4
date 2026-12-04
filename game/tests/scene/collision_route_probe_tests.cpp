#include "core/scene/collision_route_probe.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
CollisionTriangle Triangle(Point3 a,Point3 b,Point3 c){return {{a,b,c},1u,0u,0u};}
CollisionRouteProbeOptions Options(Point3 start,Point3 goal){
    CollisionRouteProbeOptions o;o.start=start;o.goal=goal;o.height=20.f;o.radius=1.f;
    o.grid_step=10.f;o.step_limit=5.f;o.grid_radius=8u;o.max_nodes=512u;return o;
}
}
int main()try{
    const std::vector<CollisionTriangle> flat{
        Triangle({-100,0,-100},{100,0,-100},{0,0,100})};
    SceneCollision collision;
    SceneMovement plane(flat);
    const auto segment=ValidateCollisionSegment(plane,collision,{0,0,0},{20,0,0},Options({0,0,0},{20,0,0}));
    Check(segment.failure==CollisionSegmentFailure::none && segment.completed_steps==4 && std::abs(segment.reached[0]-20.f)<.01f,"direct segment");
    const auto offFloor=ValidateCollisionSegment(plane,collision,{0,0,0},{150,0,0},Options({0,0,0},{150,0,0}));
    Check(offFloor.failure==CollisionSegmentFailure::missing_ground && offFloor.completed_steps>0,"segment missing-ground classification");
    const auto direct=ProbeCollisionRoute(plane,collision,Options({0,0,0},{20,0,0}));
    Check(direct.found && !direct.points.empty(),"flat route was not found");
    auto stacked=flat;stacked.push_back(Triangle({-100,100,-100},{100,100,-100},{0,100,100}));
    SceneMovement layers(stacked);
    auto o=Options({0,0,0},{0,100,0});o.grid_radius=3u;
    const auto separated=ProbeCollisionRoute(layers,collision,o);
    Check(!separated.found && separated.nearest_distance>90.f,"stacked floor was falsely connected");
    const std::vector<CollisionTriangle> ramp{
        Triangle({-40,0,-40},{40,40,-40},{-40,0,40}),
        Triangle({40,40,-40},{40,40,40},{-40,0,40})};
    SceneMovement incline(ramp);
    const auto ascent=ProbeCollisionRoute(incline,collision,Options({-30,5,0},{30,35,0}));
    Check(ascent.found && std::abs(ascent.points.back()[1]-35.f)<1.f,"continuous ramp was not traversed");
    std::cout<<"isolated player movement route, stacked layers and ramp passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
