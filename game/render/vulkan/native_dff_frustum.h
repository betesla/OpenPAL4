#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace pal4::vulkan {
struct DffBounds { std::array<double,3> min{}, max{}; bool valid{}; };
struct DffFrustumPlane { std::array<double,3> normal{}; double distance{}; };
struct DffValidatedFrustum {
    std::array<DffFrustumPlane,6> planes{};
    bool valid{};
    bool reorderSafe{true};
    explicit DffValidatedFrustum(const std::array<DffFrustumPlane,6>& source):planes(source),valid(true) {
        for(const auto& p:planes) {
            double n=0;for(double x:p.normal){if(!std::isfinite(x)){valid=false;return;} if(std::abs(x)>std::numeric_limits<float>::max())reorderSafe=false; n+=x*x;}
            if(std::abs(p.distance)>std::numeric_limits<float>::max())reorderSafe=false;
            if(!std::isfinite(p.distance)||!std::isfinite(n)||n<1e-20){valid=false;return;}
        }
    }
};
using DffMatrix = std::array<std::array<double,3>,4>;
struct DffWorldBox {
    std::array<double,3> extent{},world{};
    bool valid{};
    bool reorderSafe{true};
    bool unitAxes{};
};
// Matrix columns are right, up, at, translation. Invalid inputs fail open.
inline DffWorldBox PrepareDffWorldBox(const DffBounds& b,const DffMatrix& m) {
    DffWorldBox box;
    if(!b.valid)return box;
    std::array<double,3> center{};
    for (int j=0;j<3;++j) {
        if (!std::isfinite(b.min[j]) || !std::isfinite(b.max[j]) || b.min[j]>b.max[j]) return box;
        if(std::abs(b.min[j])>std::numeric_limits<float>::max() || std::abs(b.max[j])>std::numeric_limits<float>::max())box.reorderSafe=false;
        center[j]=(b.min[j]+b.max[j])*0.5; box.extent[j]=(b.max[j]-b.min[j])*0.5;
    }
    for (const auto& col:m) for(double x:col) {if(!std::isfinite(x)) return box; if(std::abs(x)>std::numeric_limits<float>::max())box.reorderSafe=false;}
    for (int i=0;i<3;++i) {box.world[i]=m[3][i]+m[0][i]*center[0]+m[1][i]*center[1]+m[2][i]*center[2]; if(std::abs(box.world[i])>std::numeric_limits<float>::max())box.reorderSafe=false;}
    box.unitAxes=m[0][1]==0 && m[0][2]==0 && m[1][0]==0 &&
                 m[1][2]==0 && m[2][0]==0 && m[2][1]==0 &&
                 std::abs(m[0][0])==1 && std::abs(m[1][1])==1 && std::abs(m[2][2])==1;
    box.valid=true;
    return box;
}
template<class Axes>
inline bool DffOutsideWithAxes(const DffWorldBox& box,const Axes& m,const DffValidatedFrustum& frustum,std::uint8_t* lastReject) {
    if(!box.valid || !frustum.valid)return false;
    // Try the last rejecting plane first only for float-range inputs, where
    // all intermediate double products are finite. Exotic data keeps the
    // original order and its existing fail-open behaviour.
    const bool bounded=box.reorderSafe && frustum.reorderSafe;
    const auto hint=lastReject && *lastReject<6 && bounded ? *lastReject : std::uint8_t{6};
    for(unsigned step=0;step<6;++step) {
        const auto index=hint<6 ? (step==0 ? hint : (step<=hint ? step-1 : step)) : step;
        const auto& p=frustum.planes[index];
        double d=-p.distance, radius=0;
        for(int i=0;i<3;++i) d+=p.normal[i]*box.world[i];
        // The projected radius is nonnegative. With finite bounded inputs a
        // center on the inner side of this plane cannot be rejected by it.
        if(bounded && d<=0)continue;
        if(box.unitAxes && bounded) {
            for(int j=0;j<3;++j)radius+=std::abs(p.normal[j])*box.extent[j];
        }else{
            for(int j=0;j<3;++j) {
                const auto& column=m[j];
                double axis=0;
                for(int i=0;i<3;++i) axis+=p.normal[i]*column[i];
                radius+=std::abs(axis)*box.extent[j];
            }
        }
        if(!std::isfinite(d) || !std::isfinite(radius)) return false;
        if(d>radius+1e-4*(1+std::abs(d)+radius)) {if(lastReject)*lastReject=static_cast<std::uint8_t>(index);return true;}
    }
    return false;
}
inline bool DffOutsideFrustum(const DffWorldBox& box,const DffMatrix& m,const DffValidatedFrustum& frustum,std::uint8_t* lastReject=nullptr) {
    return DffOutsideWithAxes(box,m,frustum,lastReject);
}
inline bool DffOutsideFrustum(const DffBounds& b,const DffMatrix& m,const DffValidatedFrustum& frustum) {
    return DffOutsideFrustum(PrepareDffWorldBox(b,m),m,frustum);
}
inline bool DffOutsideFrustum(const DffBounds& b,const std::array<std::array<double,3>,4>& m,
                              const std::array<DffFrustumPlane,6>& planes) {
    return DffOutsideFrustum(b,m,DffValidatedFrustum(planes));
}
}
