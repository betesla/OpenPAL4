#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace pal4::portable {
// SDL device is explicitly opened as native signed 16-bit stereo.
inline void ApplyDialogueGain(void* buffer,std::size_t bytes,unsigned percent) noexcept {
    auto* p=static_cast<unsigned char*>(buffer);percent=std::min(percent,300u);
    if(percent==100)return;
    for(std::size_t i=0;i+1<bytes;i+=2){
        std::int16_t value;std::memcpy(&value,p+i,2);
        const auto scaled=std::clamp<std::int32_t>(std::int32_t(value)*std::int32_t(percent)/100,-32768,32767);
        value=static_cast<std::int16_t>(scaled);std::memcpy(p+i,&value,2);
    }
}
}
