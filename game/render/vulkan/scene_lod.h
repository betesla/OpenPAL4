#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace pal4::vulkan {
// Approximate the screen height of a 100-unit character at its local
// origin. Unlike a raw distance this responds to camera zoom and model
// scale. Reject orthographic/invalid projections and points behind the eye.
inline bool SmallProjectedSkin(const std::array<float,16>& mvp,float height,float pixels) noexcept {
    const float w=mvp[15];
    if(!(w>0.f) || !std::isfinite(w) || !(height>0.f) || !(pixels>0.f))return false;
    const float scale2=mvp[1]*mvp[1]+mvp[5]*mvp[5]+mvp[9]*mvp[9];
    const float factor=50.f*height/pixels;
    return scale2>0.f && w*w>factor*factor*scale2 &&
        (mvp[3]!=0.f || mvp[7]!=0.f || mvp[11]!=0.f);
}
// Upper bound on a prop's projected screen footprint.
// This uses the actual positive-height Vulkan viewport, not game coordinates
// or an assumed FOV. A camera cut through a box always selects original detail.
struct SceneLodProjection {
    double pixels{};
    bool valid{};
};

inline SceneLodProjection ProjectSceneLod(const std::array<double,3>& center,const std::array<double,3>& half,
        const std::array<float,16>& mvp,std::uint32_t width,std::uint32_t height) noexcept {
    if(!width || !height)return {};
    for(auto v:half)if(!(v>=0.))return {};
    double clip[4],radius[4]{};
    for(unsigned i=0;i<4;++i){
        clip[i]=mvp[12+i];
        for(unsigned j=0;j<3;++j){
            const double v=mvp[4*j+i];
            clip[i]+=v*center[j];
            radius[i]+=std::abs(v)*half[j];
        }
        if(!std::isfinite(clip[i]) || !std::isfinite(radius[i]))return {};
    }
    const double nearW=clip[3]-radius[3];
    if(nearW<=1.e-5 || clip[2]-radius[2]<=1.e-5)return {};
    SceneLodProjection result{};
    for(unsigned i=0;i<2;++i){
        const auto size=i==0?width:height;
        const double q=clip[i]/clip[3];
        double r=0;
        for(unsigned j=0;j<3;++j){
            const double a=std::abs(mvp[4*j+i]-q*mvp[4*j+3]);
            r+=a*half[j];
        }
        // |(X - qW)/W| bounds all corners of the box.
        const double delta=r/nearW;
        result.pixels=std::max(result.pixels,size*delta);
    }
    result.valid=result.pixels>0 && std::isfinite(result.pixels);
    return result;
}

struct SceneLodChoice {
    bool singleCoverage{};
    void Select(SceneLodProjection p) noexcept {
        // Keep the solid interval. Only drop the low-alpha fringe pass on
        // small props. Use a wider band for exiting to avoid yaw flicker.
        singleCoverage=p.valid && p.pixels<(singleCoverage?180.:144.);
    }
};
}
