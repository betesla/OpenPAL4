#include "core/scene/floor_connectivity_probe.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <stdexcept>
namespace pal4::portable {
namespace {
using Vertex=std::array<std::uint32_t,3>;using Edge=std::array<Vertex,2>;
Vertex Key(Point3 p){Vertex k{};for(unsigned i=0;i<3;++i){if(!std::isfinite(p[i]))throw std::invalid_argument("nonfinite floor vertex");k[i]=p[i]==0.f?0u:std::bit_cast<std::uint32_t>(p[i]);}return k;}
struct EdgeUse{std::uint32_t face;Point3 midpoint;};
}
FloorConnectivityResult FindFloorConnectivity(std::span<const CollisionTriangle> floor,Point3 start,Point3 goal,float above,float below,std::size_t max_faces){
    if(floor.size()>1000000 || !max_faces || max_faces>1000000)throw std::invalid_argument("invalid floor graph bounds");
    FloorConnectivityResult out;out.start=FindFloorFromAbove(floor,start,above,below);out.goal=FindFloorFromAbove(floor,goal,above,below);if(!out.start||!out.goal)return out;
    std::map<Edge,std::vector<EdgeUse>> edges;
    for(std::uint32_t i=0;i<floor.size();++i)for(unsigned e=0;e<3;++e){auto a=floor[i].points[e],b=floor[i].points[(e+1)%3];auto ka=Key(a),kb=Key(b);if(ka==kb)continue;if(kb<ka)std::swap(ka,kb);
        Point3 midpoint{};for(unsigned j=0;j<3;++j)midpoint[j]=float((double(a[j])+double(b[j]))*.5);edges[Edge{ka,kb}].push_back({i,midpoint});}
    struct Neighbor{std::uint32_t face;Point3 portal;};std::vector<std::vector<Neighbor>> graph(floor.size());
    for(const auto& [edge,uses]:edges){(void)edge;if(uses.size()>2){++out.ambiguous_edges;continue;}if(uses.size()!=2 || uses[0].face==uses[1].face)continue;++out.shared_edges;graph[uses[0].face].push_back({uses[1].face,uses[0].midpoint});graph[uses[1].face].push_back({uses[0].face,uses[0].midpoint});}
    const auto absent=std::numeric_limits<std::uint32_t>::max();std::vector<std::uint32_t> parent(floor.size(),absent);std::vector<Point3> portal(floor.size());std::deque<std::uint32_t> pending;
    auto first=out.start->triangle,last=out.goal->triangle;parent[first]=first;pending.push_back(first);
    while(!pending.empty() && out.visited<max_faces){auto f=pending.front();pending.pop_front();++out.visited;if(f==last){out.found=true;break;}for(auto n:graph[f])if(parent[n.face]==absent){parent[n.face]=f;portal[n.face]=n.portal;pending.push_back(n.face);}}
    if(out.found){for(auto f=last;f!=first;f=parent[f])out.portals.push_back({parent[f],f,portal[f]});std::reverse(out.portals.begin(),out.portals.end());}return out;
}
}
