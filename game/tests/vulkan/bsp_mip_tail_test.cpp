#include "../../render/vulkan/bsp_mip_tail.h"
#include <stdexcept>

static void Check(bool ok){if(!ok)throw std::runtime_error("BSP mip chain mismatch");}
int main(){
    using pal4::vulkan::BspMipTail;
    constexpr unsigned w=256,h=128,stride=w*4+12;
    std::vector<std::uint8_t> rgba(h*stride,0);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        auto* p=rgba.data()+y*stride+x*4;
        p[0]=static_cast<std::uint8_t>(x);p[1]=static_cast<std::uint8_t>(y);
        p[2]=((x+y)%2)?255:0;p[3]=255;
    }
    auto original=rgba;
    BspMipTail tail;
    tail.Build(rgba.data(),w,h,stride);
    Check(tail.count==4 && rgba==original);
    unsigned offset=0;
    for(unsigned n=0;n<tail.count;++n){
        auto [a,b,start]=tail.levels[n];
        unsigned div=2u<<n;
        Check(start==offset && a==w/div && b==h/div);
        for(unsigned y=0;y<b;++y)for(unsigned x=0;x<a;++x){
            const auto* p=tail.data.data()+offset;
            Check(p[0]==x*div+div/2 && p[1]==y*div+div/2 && p[2]==128 && p[3]==255);
            offset+=4;
        }
    }
    Check(tail.data.size()==offset);
    rgba[(h-1)*stride+4*w-1]=254;
    tail.Build(rgba.data(),w,h,stride);Check(!tail.count && tail.data.empty());
    tail.Build(original.data(),w,h-1,stride);Check(!tail.count);
    tail.Build(original.data(),w,h,w*4-1);Check(!tail.count);
    tail.Build(original.data(),32,32,stride);Check(tail.count==2);
    tail.Build(nullptr,w,h,stride);Check(!tail.count && tail.data.empty());
}
