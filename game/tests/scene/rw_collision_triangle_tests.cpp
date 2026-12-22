#include "core/scene/rw_collision_triangle.h"
#include <bit>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using Words=std::array<std::uint32_t,3>;
std::array<float,3> Decode(Words words) {
    return {std::bit_cast<float>(words[0]),std::bit_cast<float>(words[1]),std::bit_cast<float>(words[2])};
}
}
int main() try {
    // Actual Q01 atomic0/triangle1399 SDK public function + macro captures.
    // World/local arithmetic deliberately yields different original-range bits.
    const std::array<Words,3> local{{{1142196803,3275483708,1087411643},
        {1140060634,3275988695,1087445828},{1141760654,3275594013,1111664490}}};
    const std::array<Words,3> world{{{3288695949,1114664788,3285470814},
        {3290437091,1112644840,3285470280},{3289132098,1114223568,3284089800}}};
    struct Case {bool local;Words start,end;std::uint32_t fraction;};
    const Case cases[]{
        {false,{3289427118,1118237336,3285446573},{3289427118,1097226564,3285446573},1053106801},
        {true,{1141465634,3273952453,1088963072},{1141465634,3278479485,1088963072},1053106801},
        {false,{3289427118,1118237367,3285446573},{3289427118,1097226192,3285446573},1053106806},
        {true,{1141465634,3273952438,1088963072},{1141465634,3278479508,1088963072},1053106804}};
    for(const auto& sample:cases) {
        const auto& words=sample.local?local:world;
        const std::array vertices{Decode(words[0]),Decode(words[1]),Decode(words[2])};
        const auto result=pal4::portable::rw_collision::LineTriangleFraction(
            Decode(sample.start),Decode(sample.end),vertices);
        if(!result || std::bit_cast<std::uint32_t>(*result)!=sample.fraction)
            throw std::runtime_error("SDK triangle fraction differs");
    }
    using Point=std::array<float,3>;
    const std::array triangle{Point{0,0,0},Point{1,0,0},Point{0,1,0}};
    const auto hit=[&](float x,float y,float from,float to) {
        return pal4::portable::rw_collision::LineTriangleFraction({x,y,from},{x,y,to},triangle);
    };
    if(hit(.2f,.2f,-1,1) || hit(.2f,.2f,0,0) || hit(.2f,.2f,1,1) ||
       hit(.2f,.2f,5e-9f,-5e-9f) || !hit(.2f,.2f,6e-9f,-6e-9f) ||
       pal4::portable::rw_collision::LineTriangleFraction({0,0,1},{0,0,-1},{}))
        throw std::runtime_error("back-face, parallel or degenerate triangle contract differs");
    if(hit(0,0,1,-1)!=.5f || hit(.5f,.5f,1,-1)!=.5f ||
       !hit(-9e-6f,.2f,1,-1) || hit(-2e-5f,.2f,1,-1) ||
       !hit(.2f,-9e-6f,1,-1) || hit(.2f,-2e-5f,1,-1) ||
       !hit(.5f,.500009f,1,-1) || hit(.5f,.50002f,1,-1))
        throw std::runtime_error("shared-edge overlap contract differs");
    if(hit(.2f,.2f,0,-1)!=0.f || hit(.2f,.2f,1,0)!=1.f ||
       !(hit(.2f,.2f,-1e-6f,-1).value_or(0)<0) ||
       !(hit(.2f,.2f,1,1e-6f).value_or(1)>1) ||
       hit(.2f,.2f,-2e-5f,-1) || hit(.2f,.2f,1,2e-5f))
        throw std::runtime_error("segment endpoints must use tolerance without clamping");
    std::cout<<"World/local fractions and one-sided segment boundaries passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
