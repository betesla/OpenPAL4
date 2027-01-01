#pragma once
#include <cstdint>
#include <vector>

namespace pal4::presentation {
inline std::vector<std::uint8_t> Bmp(const auto& source){
    // Negative height selects the framebuffer's top-down row order.
    const auto size=static_cast<std::uint32_t>(source.rgba.size());
    std::vector<std::uint8_t> result(54u+size);
    const auto write=[&](unsigned offset,std::uint32_t value){
        for(unsigned i=0;i<4;++i)result[offset+i]=static_cast<std::uint8_t>(value>>(8*i));
    };
    result[0]='B';result[1]='M';
    write(2,size+54u);write(10,54);write(14,40);write(18,source.width);
    write(22,static_cast<std::uint32_t>(-source.height));
    result[26]=1;result[28]=32;write(34,size);
    for(unsigned i=0;i<size;i+=4){
        result[i+54]=source.rgba[i+2];result[i+55]=source.rgba[i+1];
        result[i+56]=source.rgba[i];result[i+57]=255;
    }
    return result;
}
}
