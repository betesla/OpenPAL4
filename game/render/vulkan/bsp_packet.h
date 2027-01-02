#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace pal4::vulkan {
// Prewarmed BSP triangle lists (including merged ones) are in world space.
// Never use this proof with a moved frame or an unprepared vertex slice.
struct BspPacketBounds {
    std::array<float,6> corner{};
    bool ready{};
    template<class Vertices>
    void Prepare(const Vertices& vertices) noexcept {
        ready=false;
        if(vertices.empty())return;
        for(unsigned i=0;i<3;++i)corner[i]=corner[i+3]=vertices.front().position[i];
        for(const auto& v:vertices)for(unsigned i=0;i<3;++i){
            const float p=v.position[i];
            if(!std::isfinite(p))return;
            corner[i]=std::min(corner[i],p);
            corner[i+3]=std::max(corner[i+3],p);
        }
        ready=true;
    }
};

class BspPacketView {
    struct Plane {
        std::array<double,4> c;
        unsigned x,y,z;
    };
    std::array<Plane,6> planes_;
    std::array<double,4> sums_;
    bool ready_{};
public:
    using Matrix=std::array<float,16>;
    static constexpr Matrix identity{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    template<class Ltm>
    static bool Identity(const Ltm& m) noexcept {
        const Matrix pose{m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,
                          m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};
        return std::memcmp(pose.data(),identity.data(),sizeof(float)*16)==0;
    }
    Matrix mvp{};
    void Reset() noexcept {ready_=false;}
    bool Ready()const noexcept{return ready_;}
    void Set(const Matrix& product) noexcept {
        mvp=product;
        ready_=false;
        for(float c:mvp)if(!std::isfinite(c))return;
        // Vulkan homogeneous clip distances: w +/- x, w +/- y, z, w - z.
        // Build once from the exact product sent to the vertex shader.
        for(unsigned i=0;i<4;++i){
            const double x=mvp[4*i],y=mvp[4*i+1],z=mvp[4*i+2],w=mvp[4*i+3];
            sums_[i]=std::abs(x)+std::abs(y)+std::abs(z)+std::abs(w);
            planes_[0].c[i]=w+x;planes_[1].c[i]=w-x;
            planes_[2].c[i]=w+y;planes_[3].c[i]=w-y;
            planes_[4].c[i]=z;planes_[5].c[i]=w-z;
        }
        for(auto& p:planes_){
            p.x=p.c[0]>0?3:0;p.y=p.c[1]>0?4:1;p.z=p.c[2]>0?5:2;
        }
        ready_=true;
    }
    bool Outside(const BspPacketBounds& bounds)const noexcept {
        if(!ready_ || !bounds.ready)return false;
        const auto& b=bounds.corner;
        // Bound cancellation in both clip coordinates before combining them.
        // Use the same conservative error budget as StaticClipBounds. Positive
        // support gives one witness for the ENTIRE box, not the first triangle.
        double magnitude=1.+sums_[3];
        for(unsigned i=0;i<3;++i)
            magnitude+=sums_[i]*std::max(std::abs(b[i]),std::abs(b[i+3]));
        if(!(magnitude<std::numeric_limits<float>::max()*.5))return false;
        const double threshold=-1.e-5*magnitude;
        for(const auto& p:planes_)
            if(p.c[0]*b[p.x]+p.c[1]*b[p.y]+p.c[2]*b[p.z]+p.c[3]<threshold)return true;
        return false;
    }
};
}
