#pragma once
#include <cmath>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <span>
namespace pal4::vulkan {
// Identity arithmetic preserves normal or positive-zero input bits. Other
// values take the existing transform path, including nonfinite and -0 UVs.
template<class T> bool IdentityUvBitsSafe(std::span<const T> values) {
    for(const auto& v:values)for(float x:{v.u,v.v})
        if(!std::isfinite(x) || std::fpclassify(x)==FP_SUBNORMAL || (x==0.f && std::signbit(x)))return false;
    return true;
}
template<class T> bool IdentityUvUnchanged(std::span<const T> saved,const T* current,bool safe) {
    return safe && (saved.empty() || (current && std::memcmp(saved.data(),current,saved.size_bytes())==0));
}
}
