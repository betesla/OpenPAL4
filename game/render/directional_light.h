#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace pal4::portable {
// World-space vector FROM a surface point TOWARDS the light. Distances are
// expressed in game world units. No renderer handle or asset ID crosses this API.
struct DirectionalLight {
    enum class Mode : std::uint8_t {off,raster,query};
    Mode mode=Mode::off;
    std::array<float,3> toLight{.48f,.82f,-.31f};
    std::array<float,3> color{1.f,.95f,.87f};
    float strength=.45f,shadow=.78f,bias=.35f,distance=40000.f;
    bool audit{};
    std::uint32_t dynamicTriangles{}; // 0 preserves the original static TLAS
    float reflection{},roughness{.3f},indirect{},bounceDistance{4000.f};
    std::array<float,3> sky{.46f,.58f,.76f};
    bool bounceEnabled()const noexcept{return enabled() && (reflection>0 || indirect>0);}
    bool valid() const noexcept{
        for(auto c:sky)if(!(c>=0 && c<=4))return false;
        if(!(reflection>=0 && reflection<=1 && roughness>=0 && roughness<=1 &&
             indirect>=0 && indirect<=1 && bounceDistance>2*bias && bounceDistance<=1.e7f))return false;
        float n=0;
        for(auto v:toLight)n+=v*v;
        for(auto c:color)if(!(c>=0 && c<=4))return false;
        return (mode==Mode::off || mode==Mode::raster || mode==Mode::query) &&
            std::isfinite(n) && n>1.e-8f && strength>=0 && strength<=1 &&
            shadow>=0 && shadow<=1 && bias>=.001f && bias<=100 &&
            distance>2*bias && distance<=1.e7f && dynamicTriangles<=65536;
    }
    bool enabled()const noexcept{return mode!=Mode::off && strength>0;}
};
}
