#pragma once
#include <algorithm>
#include <memory>
#include <filesystem>
#include <stdexcept>
#include <vector>
#include <cstdint>

namespace pal4::sdl_game::recording {
inline constexpr int fps=24,bitrate=4'000'000;
inline constexpr int SamplingRate(bool clean) noexcept{return clean?30:fps;}
inline constexpr std::uint64_t pixelsLimit=3840ull*2160;
inline constexpr std::int64_t period=1'000'000/fps;
struct Frame {
    std::int64_t us{};
    std::vector<std::uint8_t> rgba;
};
struct Codec {
    virtual ~Codec()=default;
    virtual void write(const Frame&,std::int64_t durationUs)=0;
    virtual void finish()=0;
};
std::unique_ptr<Codec> OpenEncoder(const std::filesystem::path&,int,int,int rate=fps);

// Top down RGBA -> BT.601 studio range Y and 2x2 box averaged UV.
// Caller supplies an even, tightly packed, aligned picture.
inline void Yuv(const Frame& f,int w,int h,std::uint8_t* dst,std::size_t bytes,bool planar=false){
    const auto n=std::size_t(w)*h;
    if(w<2||h<2||(w|h)&1||n>pixelsLimit||n*4!=f.rgba.size()||!dst||bytes<n+n/2)
        throw std::runtime_error("pixel layout");
    auto* u=dst+n;
    auto* v=u+(planar?n/4:1);
    for(int y=0;y<h;y+=2)for(int x=0;x<w;x+=2){
        int r=0,g=0,b=0;
        for(int j=0;j<2;++j)for(int i=0;i<2;++i){
            const auto k=(y+j)*w+x+i;
            const auto* p=f.rgba.data()+4*k;
            dst[k]=std::uint8_t(((66*p[0]+129*p[1]+25*p[2]+128)>>8)+16);
            r+=p[0];g+=p[1];b+=p[2];
        }
        const auto k=((y/2)*(w/2)+x/2)*(planar?1:2);
        u[k]=std::uint8_t(((-38*r-74*g+112*b+512)>>10)+128);
        v[k]=std::uint8_t(((112*r-94*g-18*b+512)>>10)+128);
    }
}
}
