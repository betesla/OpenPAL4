#include "core/scene/floor_connectivity_probe.h"
#include <stdexcept>
using namespace pal4::portable;
int main(){
    auto triangle=[](Point3 a,Point3 b,Point3 c){CollisionTriangle t{};t.points={a,b,c};return t;};
    std::vector<CollisionTriangle> floor{
        triangle({0,0,0},{10,0,0},{0,0,10}),
        triangle({10,0,0},{10,10,10},{0,0,10}),
        triangle({10,0,0},{20,10,0},{10,10,10}),
        triangle({0,20,0},{10,20,0},{0,20,10})};
    const auto ramp=FindFloorConnectivity(floor,{1,0,1},{15,7,2},1,1);
    if(!ramp.found || ramp.portals.size()!=2 || ramp.start->triangle!=0 || ramp.goal->triangle!=2 || ramp.portals[1].midpoint[1]!=5)throw std::logic_error("connected 3D ramp");
    const auto stacked=FindFloorConnectivity(floor,{1,0,1},{1,20,1},1,1);
    if(stacked.found || !stacked.start || !stacked.goal || stacked.goal->triangle!=3)throw std::logic_error("overlapping height layers must not connect");
    const auto bounded=FindFloorConnectivity(floor,{1,0,1},{15,7,2},1,1,1);
    if(bounded.found || bounded.visited!=1)throw std::logic_error("face limit");
}
