#pragma once
#include "core/characters/player_display_settings.h"
#include <algorithm>
#include <cstdint>
#include <array>
#include <map>
#include <string>
#include <vector>

namespace pal4::portable::quality {
struct Tile {std::string member;std::array<int,4> rect;};
// Design-space breakpoints: 800x600, 1067x600, 1334x600, 800x1200.
// Interpolate the narrow interval, extend authored anchors beyond the second
// sample, independently resolve the tall axis. Includes reparenting offsets.
struct ResponsiveRect {
    std::array<float,16> points{};
    std::array<float,4> resolve(int w,int h)const{
        if(w<=0||h<=0)return {};
        const auto scale=std::min(w/800.f,h/600.f);
        const auto x=std::clamp((w/scale-800.f)/267.f,0.f,8.f);
        const auto y=std::clamp((h/scale-600.f)/600.f,0.f,4.f);
        std::array<float,4> result{};
        for(unsigned i=0;i<4;++i){
            const auto value=points[i]+std::min(1.f,x)*(points[i+4]-points[i])
                +std::max(0.f,x-1.f)*(points[i+8]-points[i+4])+y*(points[i+12]-points[i]);
            result[i]=std::clamp(value,i<2?-16384.f:0.f,16384.f);
        }
        return result;
    }
};
struct Placement {
    std::string name,under;
    // x, y, width, height in design units; x and width follow horizontal gutter.
    std::array<float,6> box{};
    std::map<std::string,std::string> skins;
    // Optional placement and parent clip; leaves legacy six-value boxes intact.
    std::vector<ResponsiveRect> responsive;
    std::array<float,4> resolve(float gutter)const{
        return {box[0]+gutter*box[4],box[1],std::max(0.f,box[2]+gutter*box[5]),box[3]};
    }
};
struct Viewport {
    std::map<std::string,Tile> tiles;
    bool exact{},nearest{};
    mutable bool applied{};
    std::map<std::string,std::vector<Placement>> pages;
    bool responsive{};
    bool matches(int w,int h)const {
        if(pages.empty()||w<=0||h<=0)return false;
        if(responsive)return true;
        const auto d=9LL*w-16LL*h;
        return exact?(d>=-16&&d<=16):3LL*w>4LL*h;
    }
};
using Lookup=std::map<std::pair<std::string,std::array<int,4>>,Tile>;
struct Policy {
    float object{},farScale{1.f};
    unsigned samples{},filter{};
    bool crop{};
    Lookup tiles;
    Viewport viewport;
    mutable std::uint64_t decodedCrops{};
    using Rows=std::vector<PlayerSettingOption>;
    void* context{};
    void (*add)(void*,Rows&){};
    void (*save)(void*,const Rows&){};
};
// Only SDL startup owns this binding. Keeps core/renderer and headless tests
// free of dependencies on the package loader or UI implementation.
inline thread_local const Policy* active{};
struct Bind {
    const Policy* prior=active;
    explicit Bind(const Policy* p){active=p;}
    ~Bind(){active=prior;}
    Bind(const Bind&)=delete;
};
inline float objectMultiplier(unsigned fallback){
    return active&&active->object>0?active->object:static_cast<float>(fallback);
}
inline float farPlane(float original){
    return active?original*active->farScale:original;
}
inline const Tile* find(const std::string& original,const std::array<int,5>& crop){
    if(!active)return nullptr;
    if(!active->viewport.tiles.empty()&&original.starts_with("imagesets/view_")&&
       crop[0]==0&&crop[1]==0&&crop[2]==1&&crop[3]==1){
        const auto it=active->viewport.tiles.find(original);
        if(it!=active->viewport.tiles.end())return &it->second;
    }
    if(active->tiles.empty())return nullptr;
    auto member=original;
    for(char& c:member)if(c>='A'&&c<='Z')c=char(c+32);
    const auto it=active->tiles.find({member,{crop[0],crop[1],crop[2],crop[3]}});
    return it==active->tiles.end()?nullptr:&it->second;
}
}
