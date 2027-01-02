#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace pal4::vulkan {

// The original RGBA8 level remains untouched. Only opaque, repeating diffuse
// maps qualify: averaging any part of a light atlas or alpha mask could change
// coverage, introduce seams or leak light from an unrelated island.
class BspMipTail {
public:
    static constexpr unsigned maxLevels=5;
    struct Level {unsigned width,height,offset;};
    std::array<Level,maxLevels-1> levels{};
    std::vector<std::uint8_t> data;
    unsigned count{};

    void Build(const std::uint8_t* pixels,unsigned width,unsigned height,unsigned stride) {
        data.clear();count=0;
        if(!pixels || !std::has_single_bit(width) || !std::has_single_bit(height) ||
           width>1024 || height>1024 || width<32 || height<32 || stride<4*width)return;
        for(unsigned y=0;y<height;++y){
            const auto* row=pixels+std::size_t(y)*stride;
            for(unsigned x=0;x<width;++x)if(row[x*4+3]!=255)return;
        }
        unsigned bytes=0;
        for(unsigned w=width,h=height;count<levels.size() && w>=16 && h>=16;){
            w/=2;h/=2;
            levels[count++]={w,h,bytes};
            bytes+=4*w*h;
        }
        // Don't read back write-combined staging memory while downsampling.
        data.resize(bytes);
        for(unsigned i=0;i<count;++i){
            const auto [w,h,offset]=levels[i];
            auto* dst=data.data()+offset;
            for(unsigned y=0;y<h;++y){
                const auto* a=pixels+std::size_t(2*y)*stride;
                const auto* b=a+stride;
                for(unsigned x=0;x<w;++x,a+=8,b+=8,dst+=4)
                    for(unsigned channel=0;channel<4;++channel)
                        dst[channel]=static_cast<std::uint8_t>((a[channel]+a[channel+4]+b[channel]+b[channel+4]+2)/4);
            }
            pixels=data.data()+offset;stride=4*w;
        }
    }
};
} // namespace pal4::vulkan
