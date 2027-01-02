#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace pal4::vulkan {
// A bind-space box belongs to an immutable native Skin, not to a camera,
// animation frame, material, or pointer-keyed global cache.
class RigidEffectBounds {
    using Point=std::array<double,3>;
    Point center_{},radius_{};
    bool checked_{},valid_{};
public:
    bool Checked()const noexcept{return checked_;}
    template<class Sample> void Build(int count,Sample sample){
        checked_=true;valid_=false;
        if(count<=0)return;
        Point lo{},hi{};
        for(int i=0;i<count;++i){
            std::array<float,3> p{};
            if(!sample(i,p))return;
            for(unsigned j=0;j<3;++j){
                if(!std::isfinite(p[j]))return;
                if(p[j]!=0 && std::abs(p[j])<std::numeric_limits<float>::min())return;
                lo[j]=i?std::min(lo[j],double(p[j])):p[j];
                hi[j]=i?std::max(hi[j],double(p[j])):p[j];
            }
        }
        for(unsigned j=0;j<3;++j){
            center_[j]=(hi[j]+lo[j])*.5;
            radius_[j]=(hi[j]-lo[j])*.5;
        }
        valid_=true;
    }
    // The only influence has weight one. Enclose the CPU pose first, then
    // the actual pixel-adjusted MVP. Widen both dot products, including
    // cancellation and subnormal inputs; never rely on a divide by w.
    bool Outside(const std::array<float,12>& pose,const std::array<float,16>& mvp)const noexcept {
        if(!valid_)return false;
        const auto transform=[](const auto& matrix,const Point& p,const Point& r,auto& c,auto& radius){
            const auto stride=c.size();
            for(unsigned i=0;i<stride;++i){
                c[i]=matrix[3*stride+i];radius[i]=0;
                double scale=std::abs(c[i]);
                for(unsigned k=0;k<3;++k){
                    const double a=matrix[stride*k+i];
                    if(a!=0 && std::abs(a)<std::numeric_limits<float>::min())return false;
                    c[i]+=a*p[k];radius[i]+=std::abs(a)*r[k];
                    scale+=std::abs(a)*(std::abs(p[k])+r[k]);
                }
                if(!(scale<std::numeric_limits<float>::max()*.5))return false;
                radius[i]+=2e-6*(1+scale);
            }
            return true;
        };
        Point p{},r{};
        std::array<double,4> c{},radius{};
        if(!transform(pose,center_,radius_,p,r)||!transform(mvp,p,r,c,radius))return false;
        double scale=1;
        for(unsigned i=0;i<4;++i)scale+=std::abs(c[i])+radius[i];
        const double e=1.1e-5*scale;
        const auto w=c[3]+radius[3]+e;
        return std::abs(c[0])-radius[0]>w || std::abs(c[1])-radius[1]>w ||
               c[2]+radius[2]<-e || c[2]-radius[2]>w;
    }
};
}
