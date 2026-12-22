#pragma once
#include "atomic_mesh.h"
#include <array>
#include <cmath>
#include <span>

namespace pal4::vulkan {
// Reject only when every decoded vertex is strictly beyond the same Vulkan
// homogeneous clip plane. Crossing the near plane is retained. Invalid math
// or missing geometry fails open. Called with the exact draw MVP.
template<class Position>
bool OutsideClip(std::span<const AtomicVertex> vertices, const std::array<float,16>& mvp,Position position) {
    if(vertices.empty()) return false;
    for(float x:mvp) if(!std::isfinite(x)) return false;
    unsigned outside=63;
    for(const auto& vertex:vertices) {
        const auto p=position(vertex);
        double v[4]={p[0],p[1],p[2],1};
        double c[4]{};
        for(double x:v) if(!std::isfinite(x)) return false;
        for(int row=0;row<4;++row) for(int col=0;col<4;++col) c[row]+=double(mvp[col*4+row])*v[col];
        for(double x:c) if(!std::isfinite(x)) return false;
        const double e=1e-5*(1+std::abs(c[0])+std::abs(c[1])+std::abs(c[2])+std::abs(c[3]));
        unsigned mask=0;
        if(c[0]<-c[3]-e) mask|=1; if(c[0]>c[3]+e) mask|=2;
        if(c[1]<-c[3]-e) mask|=4; if(c[1]>c[3]+e) mask|=8;
        if(c[2]<-e) mask|=16; if(c[2]>c[3]+e) mask|=32;
        outside&=mask;
        if(!outside) return false;
    }
    return outside!=0;
}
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
}
