#include "core/scene/world.h"
#include "core/extensions/locomotion/support.h"
#include "core/scene/scene.h"
#include "core/base/frame_profile.h"
#include "core/scene/collision_triangle_containment.h"
#include <bit>
#include <algorithm>
#include <limits>
#include <numeric>
#include <cmath>
#include <cstring>
#include <istream>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
template<class T> T Read(std::istream& s) {
    T value{}; Require(bool(s.read(reinterpret_cast<char*>(&value),sizeof value)),"truncated world resource"); return value;
}
void Finite(float x) { Require(std::isfinite(x),"non-finite world resource"); }
void Finite(Point3 p) { for (float x:p) Finite(x); }
std::uint32_t Header(std::istream& s,const char* expected,std::uint32_t maximum=1) {
    static_assert(std::endian::native==std::endian::little);
    char magic[4]{}; Require(bool(s.read(magic,4)),"truncated world header");
    const auto version=Read<std::uint32_t>(s);
    Require(!std::memcmp(magic,expected,4) && version>=1 && version<=maximum,"unsupported world resource");
    return version;
}
void End(std::istream& s) { Require(s.peek()==std::char_traits<char>::eof(),"world resource has trailing bytes"); }
std::string Name(std::istream& s) {
    const auto length=Read<std::uint32_t>(s); Require(length>0 && length<=64,"invalid resource name length");
    std::string name(length,'\0'); Require(bool(s.read(name.data(),length)),"truncated resource name");
    Require(name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos,"invalid resource name");
    return name;
}
}
CollisionMesh ReadCollision(std::istream& stream) {
    const auto version=Header(stream,"P4CL",2); const auto floor=Read<std::uint32_t>(stream),wall=Read<std::uint32_t>(stream);
    Require(floor>0 && std::uint64_t(floor)+wall<=1000000,"invalid collision triangle count");
    CollisionMesh mesh; mesh.floor.resize(floor); mesh.wall.resize(wall);
    for (auto* triangles:{&mesh.floor,&mesh.wall}) for (auto& triangle:*triangles) {
        for (auto& p:triangle.points) { p=Read<Point3>(stream); Finite(p); }
        triangle.atomic=Read<std::uint32_t>(stream); triangle.material=Read<std::uint32_t>(stream);
        triangle.triangle=Read<std::uint32_t>(stream);
        if(version==2) {
            const auto present=Read<std::uint32_t>(stream);
            const auto rgba=Read<std::array<std::uint32_t,3>>(stream);
            Require(present<=1,"invalid collision attribute flag");
            Require(present || rgba==std::array<std::uint32_t,3>{},"colors on uncolored collision triangle");
            triangle.attributes_known=true;
            if(present)triangle.rgba=rgba;
        }
    }
    End(stream); return mesh;
}
std::optional<FloorHit> FindFloor(const CollisionMesh& mesh,Point3 position,float above,float below) {
    Finite(position); Finite(above); Finite(below); Require(above>=0 && below>=0,"negative floor query range");
    std::optional<FloorHit> result; float distance=0;
    for (std::size_t i=0;i<mesh.floor.size();++i) {
        Point3 hit{};
        if (!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(position,{0,-1,0},mesh.floor[i].points,&hit)) continue;
        const float difference=hit[1]-position[1];
        if (difference>above || -difference>below) continue;
        if (!result || std::abs(difference)<distance) {
            result=FloorHit{hit,static_cast<std::uint32_t>(i)}; distance=std::abs(difference);
        }
    }
    return result;
}
std::optional<FloorHit> ClosestFloorSegment(std::span<const CollisionTriangle> triangles,Point3 from,Point3 to) {
    Finite(from); Finite(to);
    const Point3 direction{to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    double length{}; for (float x:direction) length+=double(x)*x;
    if(length==0)return {};
    std::optional<FloorHit> nearest;
    double best=length;
    for(std::size_t index=0;index<triangles.size();++index){
        Point3 hit{};
        if (!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(from,direction,triangles[index].points,&hit)) continue;
        double projection{}; for (int i=0;i<3;++i) projection+=double(hit[i]-from[i])*direction[i];
        if(projection>=0 && projection<=best){
            if(!nearest || projection<best)nearest=FloorHit{hit,static_cast<std::uint32_t>(index)};
            best=projection;
        }
    }
    return nearest;
}
bool SegmentBlocked(const CollisionMesh& mesh,Point3 from,Point3 to) {
    Finite(from); Finite(to);
    const Point3 direction{to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    double length{}; for (float x:direction) length+=double(x)*x;
    if (length==0) return false;
    for (const auto& triangle:mesh.wall) {
        Point3 hit{};
        if (!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(from,direction,triangle.points,&hit)) continue;
        double projection{}; for (int i=0;i<3;++i) projection+=double(hit[i]-from[i])*direction[i];
        if (projection>=0 && projection<=length) return true;
    }
    return false;
}
struct WorldSegmentIndex {
    struct Node { Point3 lo{},hi{}; std::uint32_t begin{},end{},left{},right{}; bool leaf{}; };
    struct Triangle { std::array<Point3,3> points{}; Point3 lo{},hi{}; };
    const void* source{};std::size_t source_size{};
    std::vector<std::array<Point3,3>> triangles;
    std::vector<Node> nodes;
    std::uint32_t Build(std::uint32_t first, std::uint32_t last,
                        const std::vector<Triangle>& source_triangles,
                        std::vector<std::uint32_t>& order) {
        Node node;node.begin=first;node.end=last;node.lo.fill(std::numeric_limits<float>::infinity());node.hi.fill(-std::numeric_limits<float>::infinity());
        for(auto i=first;i<last;++i)for(unsigned a=0;a<3;++a){const auto& t=source_triangles[order[i]];node.lo[a]=std::min(node.lo[a],t.lo[a]);node.hi[a]=std::max(node.hi[a],t.hi[a]);}
        const auto id=static_cast<std::uint32_t>(nodes.size());nodes.push_back(node);
        if(last-first<=12){
            nodes[id].leaf=true;
            for(auto i=first;i<last;++i) triangles.push_back(source_triangles[order[i]].points);
            return id;
        }
        unsigned axis=0;for(unsigned a=1;a<3;++a)if(double(node.hi[a])-node.lo[a]>double(node.hi[axis])-node.lo[axis])axis=a;
        const auto mid=first+(last-first)/2;
        std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+last,[&](auto a,auto b){
            const auto& x=source_triangles[a];const auto& y=source_triangles[b];return double(x.lo[axis])+x.hi[axis]<double(y.lo[axis])+y.hi[axis];});
        const auto left=Build(first,mid,source_triangles,order);
        const auto right=Build(mid,last,source_triangles,order);
        nodes[id].left=left;nodes[id].right=right;return id;
    }
};
void BuildWorldSegmentIndex(Scene& scene) {
    auto index=std::make_shared<WorldSegmentIndex>();index->source=scene.vertices.data();index->source_size=scene.vertices.size();
    const auto count=scene.vertices.size()/3;
    if(count>std::numeric_limits<std::uint32_t>::max())throw std::length_error("world segment index too large");
    index->triangles.reserve(count);
    std::vector<WorldSegmentIndex::Triangle> source_triangles;
    source_triangles.reserve(count);
    for(std::size_t i=0;i<count;++i){WorldSegmentIndex::Triangle t;t.lo.fill(std::numeric_limits<float>::infinity());t.hi.fill(-std::numeric_limits<float>::infinity());
        for(unsigned j=0;j<3;++j)for(unsigned a=0;a<3;++a){const float v=scene.vertices[i*3+j].position[a];
            if(!std::isfinite(v)){scene.world_segment_index.reset();return;}
            t.points[j][a]=v;t.lo[a]=std::min(t.lo[a],v);t.hi[a]=std::max(t.hi[a],v);}
        source_triangles.push_back(t);}
    std::vector<std::uint32_t> order(count);
    std::iota(order.begin(),order.end(),0u);
    if(count)index->Build(0,static_cast<std::uint32_t>(count),source_triangles,order);
    scene.world_segment_index=std::move(index);
}
SupportIndex SupportIndex::Build(const Scene& scene,const CollisionMesh& collision){
    const auto build=[](std::size_t count,auto point){
        if(count>1000000)throw std::length_error("support index exceeds triangle budget");
        auto index=std::make_shared<WorldSegmentIndex>();
        std::vector<WorldSegmentIndex::Triangle> triangles(count);
        for(std::size_t i=0;i<count;++i){
            auto& t=triangles[i];
            for(unsigned j=0;j<3;++j)for(unsigned a=0;a<3;++a){
                const float x=point(i,j,a);Finite(x);t.points[j][a]=x;
                t.lo[a]=j?std::min(t.lo[a],x):x;t.hi[a]=j?std::max(t.hi[a],x):x;
            }
        }
        std::vector<std::uint32_t> order(count);std::iota(order.begin(),order.end(),0u);
        if(count)index->Build(0,static_cast<std::uint32_t>(count),triangles,order);
        return index;
    };
    auto visual=scene.world_segment_index;
    if(!visual || visual->source!=scene.vertices.data() || visual->source_size!=scene.vertices.size())
        visual=build(scene.vertices.size()/3,[&](auto i,auto j,auto a){return scene.vertices[3*i+j].position[a];});
    return {visual,build(collision.floor.size(),[&](auto i,auto j,auto a){return collision.floor[i].points[j][a];})};
}
bool SupportIndex::probe(Point3 o,bool follow,float& y,Point3& normal,bool& fromVisual)const noexcept{
    struct Hit {float y{};Point3 normal{};bool found{},layered{};};
    auto trace=[&](const auto& index,float reference){
        Hit hit;
        if(!index || index->nodes.empty())return hit;
        std::array<std::uint32_t,64> pending{};unsigned n=1;
        while(n){
            const auto& node=index->nodes[pending[--n]];
            if(o[0]<node.lo[0] || o[0]>node.hi[0] || o[2]<node.lo[2] || o[2]>node.hi[2] ||
               o[1]+18<node.lo[1] || o[1]-18>node.hi[1])continue;
            if(!node.leaf){pending[n++]=node.left;pending[n++]=node.right;continue;}
            for(auto i=node.begin;i<node.end;++i){
                const auto& p=index->triangles[i];
                const auto& a=p[0];
                const float x=p[1][0]-a[0],z=p[1][2]-a[2],b=p[1][1]-a[1];
                const float u=p[2][0]-a[0],w=p[2][2]-a[2],c=p[2][1]-a[1];
                const float dx=o[0]-a[0],dz=o[2]-a[2],det=x*w-z*u;
                if(std::abs(det)<1.e-8f)continue;
                const float s=(dx*w-dz*u)/det,t=(x*dz-z*dx)/det;
                if(s<-.00001f || t<-.00001f || s+t>1.00001f)continue;
                const float h=a[1]+s*b+t*c;
                if(!(std::abs(h-o[1])<=18.f))continue;
                const float nx=(z*c-b*w)/det,nz=(b*u-x*c)/det;
                const float ny=1.f/std::sqrt(1+nx*nx+nz*nz);
                if(!(ny>=.6f))continue;
                if(hit.found){
                    hit.layered|=std::abs(h-hit.y)>1;
                    const float d=std::abs(h-reference),best=std::abs(hit.y-reference);
                    if(d>best || (d==best && h<=hit.y))continue;
                }
                hit.found=true;hit.y=h;hit.normal={nx*ny,ny,nz*ny};
            }
        }
        return hit;
    };
    auto best=trace(visual,o[1]);fromVisual=best.found;
    if(!best.found || (follow && best.layered)){
        const auto nav=trace(floor,o[1]);
        if(!best.found)best=nav;
        else if(nav.found && std::abs(nav.y-best.y)>.5f)best=trace(visual,nav.y);
    }
    if(!best.found)return false;
    y=best.y;normal=best.normal;return true;
}

bool WorldSegmentBlocked(const Scene& scene,Point3 from,Point3 to) {
    profile::Scope timing("world.segment_query");
    Finite(from);Finite(to);const Point3 direction{to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    double length{};for(float x:direction)length+=double(x)*x;if(length==0)return false;
    const auto& index=scene.world_segment_index;
    if(index && index->source==scene.vertices.data() && index->source_size==scene.vertices.size() &&
       std::isfinite(length) && !index->nodes.empty()){
        // Original acceptance checks only the hit's projection onto the
        // segment, not its perpendicular distance. Cull solely on that same
        // scalar interval; an ordinary segment AABB would change semantics.
        const auto possible=[&](const Point3& lo,const Point3& hi){
            double low=0,high=0,scale=1;
            for(unsigned a=0;a<3;++a){const double d=direction[a];const double x=(double(lo[a])-from[a])*d,y=(double(hi[a])-from[a])*d;
                low+=std::min(x,y);high+=std::max(x,y);
                scale+=(std::max({std::abs(double(lo[a])),std::abs(double(hi[a])),std::abs(double(from[a]))})+1.0)*std::abs(d);}
            const double margin=scale*std::numeric_limits<float>::epsilon()*128.0;
            return high>=-margin && low<=length+margin;
        };
        // Median splits and a uint32 triangle count bound depth below 33.
        std::array<std::uint32_t,64> stack{};std::size_t pending=0;stack[pending++]=0;
        while(pending){const auto id=stack[--pending];const auto& node=index->nodes[id];if(!possible(node.lo,node.hi))continue;
            if(!node.leaf){stack[pending++]=node.right;stack[pending++]=node.left;continue;}
            for(auto i=node.begin;i<node.end;++i){const auto& points=index->triangles[i];Point3 hit{};
                if(!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(from,direction,points,&hit))continue;
                double projection{};for(unsigned a=0;a<3;++a)projection+=double(hit[a]-from[a])*direction[a];
                if(projection>=0 && projection<=length)return true;}
        }
        return false;
    }
    for(std::size_t i=0;i+2<scene.vertices.size();i+=3) {
        std::array<Point3,3> points{};for(unsigned j=0;j<3;++j)for(unsigned axis=0;axis<3;++axis)points[j][axis]=scene.vertices[i+j].position[axis];
        Point3 hit{};if(!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(from,direction,points,&hit))continue;
        double projection{};for(unsigned axis=0;axis<3;++axis)projection+=double(hit[axis]-from[axis])*direction[axis];
        if(projection>=0 && projection<=length)return true;
    }
    return false;
}
std::optional<FloorHit> FindFloorFromAbove(std::span<const CollisionTriangle> triangles,Point3 position,float above,float below) {
    Finite(position);Finite(above);Finite(below);Require(above>=0 && below>=0,"negative floor query range");
    Finite(position[1]+above);Finite(position[1]-below);
    if(above==0 && below==0)return {};
    std::optional<FloorHit> result;
    for(std::size_t i=0;i<triangles.size();++i) {
        Point3 hit{};
        if(!pal4::CollisionTriangleContainment::IntersectLineWithTriangle(position,{0,-1,0},triangles[i].points,&hit))continue;
        const float difference=hit[1]-position[1];
        if(difference>above || -difference>below)continue;
        if(!result || hit[1]>result->position[1])result=FloorHit{hit,static_cast<std::uint32_t>(i)};
    }
    return result;
}
LevelDefinition ReadLevel(std::istream& stream) {
    Header(stream,"P4LV"); LevelDefinition level; level.world=Name(stream); level.actor=Name(stream);
    Require(level.actor.starts_with("actor_"),"level actor must reference an actor resource");
    level.position=Read<Point3>(stream); Finite(level.position); level.yaw=Read<float>(stream); Finite(level.yaw);
    End(stream); return level;
}
std::array<float,16> InstanceMatrix(Point3 position,float yaw_degrees) {
    Finite(position); Finite(yaw_degrees);
    const float yaw=std::remainder(yaw_degrees,360.f)*.017453292519943295f;
    const float c=std::cos(yaw),s=std::sin(yaw);
    return {c,0,-s,0,0,1,0,0,s,0,c,0,position[0],position[1],position[2],1};
}
std::array<float,16> InstanceMatrix(Point3 position,Point3 rotation) {
    Finite(position);Finite(rotation);
    if(rotation[0]==0 && rotation[2]==0)return InstanceMatrix(position,rotation[1]);
    std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,1,0,position[0],position[1],position[2],1};
    // GameResourceManager 0x6668D4/8E8/8FC: X, Y, Z POSTCONCAT.
    for(unsigned axis=0;axis<3;++axis) {
        const float radians=std::remainder(rotation[axis],360.f)*.017453292519943295f;
        const float c=std::cos(radians),s=std::sin(radians);
        for(unsigned column=0;column<3;++column) {
            const unsigned a=(axis+1)%3,b=(axis+2)%3;
            const float x=matrix[column*4+a],y=matrix[column*4+b];
            matrix[column*4+a]=c*x-s*y;matrix[column*4+b]=s*x+c*y;
        }
    }
    return matrix;
}
}  // namespace pal4::portable
