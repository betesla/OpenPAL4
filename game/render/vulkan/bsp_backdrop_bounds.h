#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace pal4::vulkan {

// A fixed world-space BSP. The shell in atomic_basic.vert is at z/w=.99999,
// not 1. A visible surface can be farther away than that, so a depth test
// alone does not permit moving the sky behind the opaque pass.
class BspBackdropBounds {
public:
    void Include(const float (&position)[3]) noexcept {
        for(unsigned i=0;i<3;++i){
            const float value=position[i];
            if(!std::isfinite(value)){invalid_=true;return;}
            if(empty_)minimum_[i]=maximum_[i]=value;
            else{
                minimum_[i]=std::min(minimum_[i],value);
                maximum_[i]=std::max(maximum_[i],value);
            }
        }
        empty_=false;
    }

    bool InFrontOfSky(const std::array<float,16>& viewProjection) const noexcept {
        if(empty_ || invalid_)return false;
        // Maximize clipZ - .99994 * clipW over the whole box. Linear in
        // world space, including boxes crossing the eye; no divide by W.
        // Reserve room for FP32 transforms and the depth-buffer comparison.
        double upper=0;
        for(unsigned i=0;i<4;++i){
            const double lo=i<3?minimum_[i]:1.,hi=i<3?maximum_[i]:1.;
            const double z=viewProjection[4*i+2],w=viewProjection[4*i+3];
            const double coefficient=z-.99994*w;
            const double padding=4.e-6*(std::abs(z)+std::abs(w))*std::max(std::abs(lo),std::abs(hi));
            upper+=std::max(coefficient*lo,coefficient*hi)+padding;
        }
        return std::isfinite(upper) && upper<0;
    }
private:
    std::array<float,3> minimum_{},maximum_{};
    bool empty_=true,invalid_{};
};

} // namespace pal4::vulkan
