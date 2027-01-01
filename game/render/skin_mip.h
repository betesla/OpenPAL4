#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace pal4::portable::skin {
// Read one authored, tightly packed BGRA8 mip. No full-resolution decode or
// gamma transform on normal/roughness masks. Caller verifies and owns bytes.
struct Mip {
    unsigned width{},height{};
    std::span<const std::byte> pixels;
};
inline Mip selectMip(std::span<const std::byte> d,unsigned edge)noexcept{
    if(d.size()<128 || !edge || edge>4096)return {};
    auto u=[&](unsigned pos){
        std::uint32_t n=0;
        for(unsigned i=0;i<4;++i)n|=std::to_integer<std::uint32_t>(d[pos+i])<<(i*8);
        return n;
    };
    if(u(0)!=0x20534444 || u(4)!=124 || u(76)!=32 || u(80)!=65 || u(84) || u(88)!=32 ||
       u(92)!=0xff0000 || u(96)!=0xff00 || u(100)!=0xff || u(104)!=0xff000000 || u(112))return {};
    unsigned w=u(16),h=u(12),levels=std::max(1u,unsigned(u(28)));
    if(!w||!h||w>8192||h>8192||levels>14||u(24)>1||(u(20)&&u(20)!=w*4))return {};
    std::size_t pos=128;
    Mip out;
    for(unsigned i=0;i<levels;++i){
        const auto size=std::size_t(w)*h*4;
        if(size>d.size()-pos || (w==1 && h==1 && i+1<levels))return {};
        if(!out.width && std::max(w,h)<=edge)out={w,h,d.subspan(pos,size)};
        pos+=size;w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    return pos==d.size()?out:Mip{};
}
}
