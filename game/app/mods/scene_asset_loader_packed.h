#pragma once
#include "../../third_party/lodepng/lodepng.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

namespace pal4::mods::scene_assets {
// PQ30: hierarchy-local, sparse 30 Hz rotations. Expand only the selected
// clip to ordinary HAnim; both the native and portable consumers see the
// same validated ANM, including signed previous-key byte offsets.
inline void unpack(std::vector<std::uint8_t>& data,std::size_t nodes,std::size_t& budget) {
    if(data.size()<4 || std::memcmp(data.data(),"PQ30",4))return;
    const auto check=[](bool ok){if(!ok)throw std::invalid_argument("Invalid PQ30 animation");};
    check(data.size()>20);
    const auto u32=[](const unsigned char* p){return p[0]|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);};
    const unsigned n=u32(&data[4]),frames=u32(&data[8]),active=u32(&data[12]),root=u32(&data[16]);
    check(n==nodes && n && n<=256 && frames>=3 && frames<=7200 && active && active<=n && root<n);
    const std::size_t expected=4*active+n*28+frames*(12+8*active);
    auto settings=lodepng_default_decompress_settings;
    settings.max_output_size=expected;
    unsigned char* p=nullptr;
    std::size_t size{};
    const auto error=lodepng_zlib_decompress(&p,&size,data.data()+20,data.size()-20,&settings);
    std::unique_ptr<unsigned char,decltype(&std::free)> owner(p,&std::free);
    check(!error && size==expected && p);
    std::vector<int> channel(n,-1);
    for(unsigned i=0;i<active;++i){
        const auto bone=u32(p+i*4);
        check(bone<n && channel[bone]<0);
        channel[bone]=int(i);
    }
    const auto keys=n*2+(frames-2)*(active+(channel[root]<0));
    const auto bytes=32u+keys*36;
    check(bytes<=32u<<20 && bytes<=budget);budget-=bytes;
    std::vector<std::uint8_t> result(bytes);
    auto* dst=result.data();
    auto put=[&](std::uint32_t x){for(unsigned i=0;i<4;++i)*dst++=std::uint8_t(x>>(8*i));};
    auto scalar=[&](float x){put(std::bit_cast<std::uint32_t>(x));};
    const float duration=float(frames-1)/30;
    put(27);put(bytes-12);put(469893221);put(256);put(1);put(keys);put(0);scalar(duration);
    const auto* bind=p+active*4;
    const auto* positions=bind+28*n;
    const auto* planes=positions+12*frames;
    std::vector<std::array<std::uint16_t,4>> delta(n);
    std::vector<std::uint32_t> prior(n,std::uint32_t(-36));
    for(unsigned t=0;t<frames;++t)for(unsigned b=0;b<n;++b){
        const int c=channel[b];
        const bool fixed=c<0 && b!=root;
        if(fixed && t>=2)continue;
        const auto offset=std::uint32_t(dst-result.data()-32);
        scalar(fixed && t?duration:float(t)/30);
        if(c>=0){
            float norm=0;std::array<float,4> q{};
            for(int k=0;k<4;++k){
                const auto* lo=planes+(8*c+2*k)*frames+t;
                auto& acc=delta[b][k];acc=std::uint16_t(acc+lo[0]+(lo[frames]<<8));
                q[k]=float(std::bit_cast<std::int16_t>(acc))/32767.f;norm+=q[k]*q[k];
            }
            check(std::abs(norm-1.f)<.001f);
            for(float v:q)scalar(v/std::sqrt(norm));
        }else for(int k=0;k<4;++k)put(u32(bind+28*b+4*k));
        const auto* pos=b==root?positions+12*t:bind+28*b+16;
        for(int k=0;k<3;++k)put(u32(pos+4*k));
        put(prior[b]);prior[b]=offset;
    }
    check(dst==result.data()+result.size());data.swap(result);
}
}
