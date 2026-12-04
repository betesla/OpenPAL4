#include "core/scene/rw_box_compat.h"
#include "core/compat/rw_pc24_arithmetic.h"
#include "core/compat/rw_math_compat.h"
#include <bit>
#include <cmath>
#include <stdexcept>
namespace pal4::portable::rw_collision {
namespace {
using rw_math::detail::RoundPc24;
double Mul(double a,double b){return RoundPc24(a*b);}
double Add(double a,double b){return RoundPc24(a+b);}
double Sub(double a,double b){return RoundPc24(a-b);}
float Store(double value){const auto result=static_cast<float>(value);if(!std::isfinite(result))throw std::invalid_argument("BOX arithmetic exceeds finite SDK float storage");return result;}
Vector3 Difference(const Vector3& a,const Vector3& b){return {Store(Sub(a[0],b[0])),Store(Sub(a[1],b[1])),Store(Sub(a[2],b[2]))};}
Vector3 Cross(const Vector3& a,const Vector3& b){return {Store(Sub(Mul(a[1],b[2]),Mul(a[2],b[1]))),Store(Sub(Mul(a[2],b[0]),Mul(a[0],b[2]))),Store(Sub(Mul(a[0],b[1]),Mul(a[1],b[0])))};}
double Dot(const Vector3& a,const Vector3& b){return Add(Add(Mul(a[1],b[1]),Mul(a[0],b[0])),Mul(a[2],b[2]));}
bool Between(double value,double a,double b){return (value>a&&value<b)||(value<a&&value>b);}
std::uint32_t Outcode(const Vector3& point,const Vector3& minimum,const Vector3& maximum){
    std::uint32_t code{};for(unsigned axis=0;axis<3;++axis){
        if(!std::isfinite(point[axis])||!std::isfinite(minimum[axis])||!std::isfinite(maximum[axis])||minimum[axis]>maximum[axis])throw std::invalid_argument("invalid BOX triangle operand");
        if(point[axis]>maximum[axis])code|=1u<<(axis*2);
        else if(point[axis]<minimum[axis])code|=2u<<(axis*2);
    }return code;
}
bool Edge(const Vector3& a,const Vector3& b,std::uint32_t crossing,const Vector3& minimum,const Vector3& maximum){
    const auto delta=Difference(b,a),fromMin=Difference(a,minimum),fromMax=Difference(a,maximum);
    for(unsigned axis=0;axis<3;++axis)for(unsigned face=0;face<2;++face)if(crossing&(1u<<(axis*2+face))){
        const auto offset=face?fromMin[axis]:fromMax[axis];bool inside=true;
        for(unsigned other=0;other<3;++other)if(other!=axis)
            inside=inside&&Between(Mul(offset,delta[other]),Mul(fromMin[other],delta[axis]),Mul(fromMax[other],delta[axis]));
        if(inside)return true;
    }
    return false;
}
}
bool IntersectBoxTriangle(const Vector3& minimum,const Vector3& maximum,const std::array<Vector3,3>& vertices){
    std::array<std::uint32_t,3> codes;
    for(unsigned i=0;i<3;++i){codes[i]=Outcode(vertices[i],minimum,maximum);if(!codes[i])return true;}
    if(codes[0]&codes[1]&codes[2])return false;
    constexpr unsigned edges[3][2]{{0,1},{0,2},{1,2}};
    for(const auto& edge:edges)if(!(codes[edge[0]]&codes[edge[1]])&&Edge(vertices[edge[0]],vertices[edge[1]],codes[edge[0]]^codes[edge[1]],minimum,maximum))return true;
    const auto first=Difference(vertices[1],vertices[0]),second=Difference(vertices[2],vertices[0]);const auto normal=Cross(first,second);
    Vector3 base=minimum,diagonal;diagonal[0]=Store(Sub(maximum[0],minimum[0]));
    for(unsigned axis=1;axis<3;++axis){
        const bool sameSign=((std::bit_cast<std::uint32_t>(normal[0])^std::bit_cast<std::uint32_t>(normal[axis]))&0x80000000u)==0;
        base[axis]=sameSign?minimum[axis]:maximum[axis];
        diagonal[axis]=sameSign?Store(Sub(maximum[axis],minimum[axis])):Store(Sub(minimum[axis],maximum[axis]));
    }
    const auto from=Difference(base,vertices[0]);const auto determinant=Store(-Dot(diagonal,normal));
    if(!Between(Dot(from,normal),0,determinant))return false;
    const auto q=Cross(from,diagonal);const auto u=Store(Dot(q,second));const auto opposite=Dot(q,first);
    return Between(u,0,determinant)&&Between(-opposite,0,determinant)&&Between(Sub(u,opposite),0,determinant);
}
bool ForAllWorldBoxIntersections(const BspWorldSource& world,const Vector3& minimum,const Vector3& maximum,const WorldBoxVisitor& visitor){
    if(!visitor)throw std::invalid_argument("BOX query requires an actual visitor");
    WorldBoxIterator sectors(world,minimum,maximum);
    while(const auto id=sectors.NextSector()){
        const auto& sector=world.sectors.at(*id);
        // Original7A4F90 skips sectors without collision data; no scan fallback.
        if(!sector.collision)continue;
        const auto& tree=*sector.collision;BoxIterator ranges(tree,minimum,maximum,minimum,maximum);
        while(const auto range=ranges.NextEntries())for(unsigned i=0;i<range->count;++i){
            const auto entry=range->start+i,index=tree.entry_map.empty()?entry:tree.entry_map.at(entry);const auto& triangle=sector.triangles.at(index);
            WorldBoxHit hit;hit.sector=*id;hit.triangle=index;
            std::array<Vector3,3> vertices;for(unsigned n=0;n<3;++n){hit.vertices[n]=&sector.vertices.at(triangle.vertices[n]);vertices[n]=*hit.vertices[n];}
            if(range->clip_flags&&!IntersectBoxTriangle(minimum,maximum,vertices))continue;
            hit.point=vertices[0];const auto normal=Cross(Difference(vertices[1],vertices[0]),Difference(vertices[2],vertices[0]));
            const auto inverse=rw_math::InvSqrt(Store(Dot(normal,normal)));
            for(unsigned axis=0;axis<3;++axis)hit.normal[axis]=Store(Mul(normal[axis],inverse));
            if(!visitor(hit))return false;
        }
    }
    return true;
}
}
