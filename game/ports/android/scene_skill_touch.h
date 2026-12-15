#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <span>

namespace pal4::android {
using HudTouchRect=std::array<float,4>;
inline bool ContainsHudTouch(HudTouchRect r,float x,float y) {
    return r[2]>0.f && r[3]>0.f && x>=r[0] && y>=r[1] && x<r[0]+r[2] && y<r[1]+r[3];
}

inline std::optional<unsigned> PickSceneSkillTouch(
        std::span<const HudTouchRect,2> buttons,std::span<const HudTouchRect> reserved,float x,float y){
    // Original art owns its exact rectangle. Expanded halo must not steal a
    // neighbor (including ordinary minimap interaction), and ties select none.
    for(unsigned i=0;i<buttons.size();++i)if(ContainsHudTouch(buttons[i],x,y))return i;
    for(const auto r:reserved)if(ContainsHudTouch(r,x,y))return {};
    std::optional<unsigned> winner;
    float best=0.f;
    bool tie=false;
    for(unsigned i=0;i<buttons.size();++i){
        const auto [left,top,width,height]=buttons[i];
        if(width<=0.f || height<=0.f)continue;
        const float dx=std::max({left-x,0.f,x-left-width});
        const float dy=std::max({top-y,0.f,y-top-height});
        const float distance=dx*dx+dy*dy;
        const float pad=std::clamp(.30f*std::min(width,height),4.f,10.f);
        if(distance>pad*pad)continue;
        if(!winner || distance<best){winner=i;best=distance;tie=false;}
        else if(distance==best)tie=true;
    }
    return tie?std::nullopt:winner;
}
}
