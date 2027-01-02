#pragma once
#include "atomic_mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <span>

namespace pal4::vulkan {
namespace clip_detail {
// A point inside the closed volume is also inside the expanded one.
// Zero here ends the test for the entire mesh, not just this vertex.
inline unsigned Planes(double x,double y,double z,double w) noexcept {
    if(std::abs(x)<=w && std::abs(y)<=w && z>=0 && z<=w)return 0;
    const double e=1e-5*(1+std::abs(x)+std::abs(y)+std::abs(z)+std::abs(w));
    unsigned mask=0;
    if(x < -w-e)mask|=1;
    if(x >  w+e)mask|=2;
    if(y < -w-e)mask|=4;
    if(y >  w+e)mask|=8;
    if(z <   -e)mask|=16;
    if(z >  w+e)mask|=32;
    return mask;
}

// Both inputs are finite binary32 (the cached transform widens to double).
// Their products are exact in binary64, and four terms cannot overflow it.
template<class Scalar,class Position>
bool Outside(std::span<const AtomicVertex> vertices,const std::array<Scalar,16>& m,Position& position) {
    unsigned common=63;
    for(const auto& vertex:vertices){
        const std::array<float,3> p=position(vertex);
        for(float x:p)if(!std::isfinite(x))return false;
        const auto dot=[&](unsigned r){
            return double(m[r])*p[0]+double(m[4+r])*p[1]+double(m[8+r])*p[2]+double(m[12+r]);
        };
        common&=Planes(dot(0),dot(1),dot(2),dot(3));
        if(!common)return false;
    }
    return !vertices.empty();
}
}

// Reject only when every decoded vertex is strictly beyond the same Vulkan
// homogeneous clip plane. Crossing the near plane is retained. Invalid math
// or missing geometry fails open. Called with the exact draw MVP.
template<class Position>
bool OutsideClip(std::span<const AtomicVertex> vertices, const std::array<float,16>& mvp,Position position) {
    for(float x:mvp) if(!std::isfinite(x)) return false;
    return clip_detail::Outside(vertices,mvp,position);
}

// Adjacent parts of a posed actor often share a transform. Cache only its
// coefficients, never a position, palette pointer or visibility decision.
class SkinClipTransform {
    std::array<float,16> previous_{};
    std::array<double,16> transform_{};
    bool valid_{};
public:
    template<class Position>
    bool Outside(std::span<const AtomicVertex> vertices,const std::array<float,16>& mvp,Position position){
        if(!valid_ || std::memcmp(previous_.data(),mvp.data(),16*sizeof(float))!=0){
            valid_=false;
            for(unsigned i=0;i<mvp.size();++i){
                if(!std::isfinite(mvp[i]))return false;
                transform_[i]=mvp[i];
            }
            previous_=mvp;
            valid_=true;
        }
        return clip_detail::Outside(vertices,transform_,position);
    }
};
inline bool AtomicOutsideClip(std::span<const AtomicVertex> vertices, const std::array<float,16>& mvp) {
    return OutsideClip(vertices,mvp,[](const AtomicVertex& v){return v.position;});
}
// Owned by a single immutable geometry entry, not by a camera or raw RW
// pointer. Changing the view, projection or object transform invalidates it.
class StaticClipResult {
    std::array<float,16> previous_{};
    bool valid_{},outside_{};
public:
    bool Outside(std::span<const AtomicVertex> vertices,const std::array<float,16>& mvp){
        if(!valid_ || previous_!=mvp){
            previous_=mvp;
            outside_=AtomicOutsideClip(vertices,mvp);
            valid_=true;
        }
        return outside_;
    }
};

// The Switch prewarms thousands of immutable meshes. Scanning every vertex
// after each camera step would erase the saved recording time. Transform the
// local AABB instead. Its support must lie strictly outside a homogeneous
// plane; an intersecting box is retained even if the triangles would miss.
class StaticClipBounds {
    std::array<double,3> center_{},half_{};
    std::array<float,16> previous_{};
    bool prepared_{},valid_{},cached_{},outside_{};
    void Prepare(std::span<const AtomicVertex> vertices) noexcept {
        prepared_=true;
        if(vertices.empty())return;
        auto low=vertices.front().position,high=low;
        for(const auto& v:vertices)for(int i=0;i<3;++i){
            if(!std::isfinite(v.position[i]))return;
            low[i]=std::min(low[i],v.position[i]);
            high[i]=std::max(high[i],v.position[i]);
        }
        for(int i=0;i<3;++i){
            center_[i]=(double(high[i])+low[i])*.5;
            half_[i]=(double(high[i])-low[i])*.5;
        }
        valid_=true;
    }
    bool Reject(const std::array<float,16>& m) const noexcept {
        // A center in the unexpanded volume is already a witness against
        // all six rejections. Test it before calculating the support radii.
        double point[4]={m[12],m[13],m[14],m[15]};
        for(int i=0;i<3;++i)
            for(int row=0;row<4;++row)
                point[row]+=double(m[4*i+row])*center_[i];
        if(std::abs(point[0])<=point[3] && std::abs(point[1])<=point[3] &&
           point[2]>=0 && point[2]<=point[3])return false;
        // The bound on absolute terms also covers cancellation in m * v.
        double c[4]{},radius[4]{},magnitude=1;
        for(int row=0;row<4;++row){
            c[row]=m[12+row];
            magnitude+=std::abs(c[row]);
            for(int i=0;i<3;++i){
                const double a=m[4*i+row],b=a*center_[i],r=std::abs(a)*half_[i];
                c[row]+=b;
                radius[row]+=r;
                magnitude+=std::abs(b)+r;
            }
        }
        if(!std::isfinite(magnitude))return false;
        const double e=1e-5*magnitude, wMax=c[3]+radius[3]+e;
        return std::abs(c[0])-radius[0]>wMax || std::abs(c[1])-radius[1]>wMax ||
               c[2]+radius[2]<-e || c[2]-radius[2]>wMax;
    }
public:
    bool Valid() const noexcept {return valid_;}
    const auto& Center() const noexcept {return center_;}
    const auto& HalfExtent() const noexcept {return half_;}
    bool Outside(std::span<const AtomicVertex> vertices,const std::array<float,16>& mvp) noexcept {
        if(!prepared_)Prepare(vertices);
        if(!valid_)return false;
        // Bitwise equality avoids sixteen scalar float comparisons on a
        // stationary view. A signed-zero change just recomputes; non-finite
        // products always fail open in Reject, including on a repeated hit.
        if(!cached_ || std::memcmp(mvp.data(),previous_.data(),16*sizeof(float))!=0){
            previous_=mvp;
            outside_=Reject(mvp);
            cached_=true;
        }
        return outside_;
    }
};
}
