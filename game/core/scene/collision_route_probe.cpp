#include "core/scene/collision_route_probe.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <stdexcept>
#include <tuple>
namespace pal4::portable {
CollisionSegmentResult ValidateCollisionSegment(SceneMovement& floor,SceneCollision& collision,Point3 from,Point3 target,const CollisionRouteProbeOptions& o){
    if(!std::isfinite(o.step_limit)||!std::isfinite(o.height)||!std::isfinite(o.radius)||o.step_limit<=0||o.height<=0||o.radius<=0)throw std::invalid_argument("invalid segment probe limits");
    for(float v:from)if(!std::isfinite(v))throw std::invalid_argument("invalid segment origin");
    for(float v:target)if(!std::isfinite(v))throw std::invalid_argument("invalid segment target");
    const auto count=std::max(1u,static_cast<unsigned>(std::ceil(std::hypot(target[0]-from[0],target[2]-from[2])/o.step_limit)));
    if(count>1024)throw std::invalid_argument("route probe segment exceeds step budget");
    CollisionSegmentResult result;result.reached=from;const float above=o.height*.35f,below=o.height*.53f;
    for(unsigned i=0;i<count;++i){Point3 d{(target[0]-from[0])/float(count-i),0,(target[2]-from[2])/float(count-i)};const auto wanted=d;
        std::array<float,4> lower{from[0],from[1]+o.height*.375f,from[2],o.radius},upper{from[0],from[1]+o.height*.625f,from[2],o.radius};collision.Resolve(upper,lower,d,o.excluded_owner);
        if(std::hypot(d[0]-wanted[0],d[2]-wanted[2])>.05f){
            const auto blocked=[&](SceneCollision* subset){if(!subset)return false;std::array<float,4> lo{from[0],from[1]+o.height*.375f,from[2],o.radius},hi{from[0],from[1]+o.height*.625f,from[2],o.radius};auto actual=wanted;subset->Resolve(hi,lo,actual,o.excluded_owner);return std::hypot(actual[0]-wanted[0],actual[2]-wanted[2])>.05f;};
            const bool wall=blocked(o.wall_only),object=blocked(o.object_only);
            result.failure=wall?(object?CollisionSegmentFailure::wall_and_object:CollisionSegmentFailure::wall):(object?CollisionSegmentFailure::object:CollisionSegmentFailure::other);return result;
        }
        Point3 next{from[0]+d[0],from[1]+d[1],from[2]+d[2]};(void)floor.SelectAndUpdate(next,above,below);
        if(!floor.CheckAndAdjust(next,above,below)){result.failure=CollisionSegmentFailure::missing_ground;return result;}
        from=next;result.reached=from;++result.completed_steps;
    }return result;
}
CollisionRouteProbeResult ProbeCollisionRoute(SceneMovement& floor,SceneCollision& collision,const CollisionRouteProbeOptions& o){
    if(!std::isfinite(o.grid_step)||!std::isfinite(o.step_limit)||!std::isfinite(o.height)||!std::isfinite(o.radius)||o.grid_step<=0||o.step_limit<=0||o.height<=0||o.radius<=0||!o.grid_radius||o.grid_radius>128||!o.max_nodes||o.max_nodes>16384)throw std::invalid_argument("invalid route probe limits");
    for(float v:o.start)if(!std::isfinite(v))throw std::invalid_argument("invalid route start");
    for(float v:o.goal)if(!std::isfinite(v))throw std::invalid_argument("invalid route goal");
    struct Node{int x,z,parent;Point3 point;};std::vector<Node> nodes;std::map<std::tuple<int,int,int>,int> seen;std::deque<int> queue;
    const float above=o.height*.35f,below=o.height*.53f;
    auto start=o.start;(void)floor.SelectAndUpdate(start,above,below);
    if(!floor.CheckAndAdjust(start,above,below))throw std::invalid_argument("route start has no matching floor");
    const auto layer=[&](float y){return static_cast<int>(std::lround((y-start[1])/10.f));};
    nodes.push_back({0,0,-1,start});seen[{0,0,0}]=0;queue.push_back(0);CollisionRouteProbeResult result;
    const auto distanceToGoal=[&](Point3 p){return std::hypot(std::hypot(p[0]-o.goal[0],p[2]-o.goal[2]),p[1]-o.goal[1]);};
    result.nearest_point=start;result.nearest_distance=distanceToGoal(start);
    const int gx=static_cast<int>(std::lround((o.goal[0]-start[0])/o.grid_step)),gz=static_cast<int>(std::lround((o.goal[2]-start[2])/o.grid_step));
    auto traverse=[&](Point3 from,Point3 target,Point3& output){
        const auto segment=ValidateCollisionSegment(floor,collision,from,target,o);output=segment.reached;
        switch(segment.failure){case CollisionSegmentFailure::none:return true;case CollisionSegmentFailure::missing_ground:++result.missing_ground;break;case CollisionSegmentFailure::wall:++result.blocked_wall;break;case CollisionSegmentFailure::object:++result.blocked_object;break;case CollisionSegmentFailure::wall_and_object:++result.blocked_wall;++result.blocked_object;break;case CollisionSegmentFailure::other:++result.blocked_other;break;}return false;
    };
    constexpr int directions[8][2]={{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};
    while(!queue.empty()&&nodes.size()<o.max_nodes){auto current=queue.front();queue.pop_front();const auto n=nodes[current];
        const auto distance=distanceToGoal(n.point);
        if(distance<result.nearest_distance){result.nearest_distance=distance;result.nearest_point=n.point;}
        Point3 reached{};
        if(std::hypot(n.point[0]-o.goal[0],n.point[2]-o.goal[2])<=o.grid_step && traverse(n.point,o.goal,reached) && std::abs(reached[1]-o.goal[1])<=10.f){nodes.push_back({gx,gz,current,reached});result.found=true;break;}
        for(auto& dir:directions){int x=n.x+dir[0],z=n.z+dir[1];if(std::abs(x)>int(o.grid_radius)||std::abs(z)>int(o.grid_radius))continue;
            Point3 target{start[0]+x*o.grid_step,n.point[1],start[2]+z*o.grid_step},p{};
            ++result.tested_edges;if(!traverse(n.point,target,p))continue;
            const auto key=std::make_tuple(x,z,layer(p[1]));if(seen.contains(key))continue;
            int id=static_cast<int>(nodes.size());nodes.push_back({x,z,current,p});seen[key]=id;queue.push_back(id);if(nodes.size()>=o.max_nodes)break;}}
    result.visited_nodes=static_cast<unsigned>(nodes.size());
    if(result.found){for(int i=static_cast<int>(nodes.size())-1;i>=0;i=nodes[i].parent)result.points.push_back(nodes[i].point);std::reverse(result.points.begin(),result.points.end());}
    return result;
}
}
