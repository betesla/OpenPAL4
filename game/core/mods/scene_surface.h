#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pal4::mods::surface {
// Coordinates are fractions of the actual viewport, not the letterboxed
// authoring canvas. Widths and hit radii are in units of 1/600 screen height.
struct Point { float x{},y{},depth{}; };
struct Stroke { Point a,b; float width{}; std::uint32_t rgba{}; };
struct Hit { Point center; float radius{}; int slot{}; float worldZ{}; };
struct Frame {
    std::string owner,key;
    std::uint64_t serial{};
    std::size_t submitted{};
    std::vector<Stroke> strokes;
    std::vector<Hit> hits;
    int pick(float x,float y,float aspect) const {
        int result=-1;
        float best=1.f,depth=1.f;
        for(const auto& h:hits){
            const float score=std::hypot((x-h.center.x)*aspect,y-h.center.y)*600/h.radius;
            if(score<best || (score==best && h.center.depth<depth)){
                result=h.slot;best=score;depth=h.center.depth;
            }
        }
        return result;
    }
};
inline thread_local Frame frame;
inline thread_local std::uint64_t nextSerial{};
inline std::optional<Point> project(const std::array<float,16>& m,const std::array<float,3>& p){
    auto row=[&](int i){return m[i]*p[0]+m[4+i]*p[1]+m[8+i]*p[2]+m[12+i];};
    const float w=row(3);
    if(!(w>0))return {};
    const Point pt{.5f+.5f*row(0)/w,.5f-.5f*row(1)/w,row(2)/w};
    if(!(pt.depth>=-1 && pt.depth<=1 && pt.x>=-.2f && pt.x<=1.2f && pt.y>=-.2f && pt.y<=1.2f))return {};
    return pt;
}
}
