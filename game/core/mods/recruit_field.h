#pragma once
#include <array>
#include "core/mods/companion_sheet.h"
#include <map>
#include <memory>
#include <string>
#include <cmath>
#include <stdexcept>
namespace pal4::mods {
struct FieldAbility {
    using Point=std::array<float,3>;
    using Crop=std::array<int,4>;
    std::string clip,effect,from,to,atlas;
    std::array<Crop,5> crops{}; // card, closed/open labels, action, casting
    Point low{},high{},landing{};
    float radius{},height{},seconds{},yaw{};
    unsigned strike{},end{};
    bool contains(const Point& p)const{
        for(unsigned i=0;i<3;++i)if(!(low[i]<p[i] && p[i]<high[i]))return false;
        return true;
    }
    bool range(const Point& a,const Point& b)const{
        auto x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
        return std::abs(y)<height && x*x+y*y+z*z<=radius*radius;
    }
};
struct CompanionGear {
    std::string name;
    unsigned slot{},level{};
    std::array<int,8> core{};
    std::array<unsigned,5> elements{};
    CompanionTraits traits;
    bool fits(unsigned at,unsigned rank)const{return level && level<=rank && (at==slot || (at==5 && slot==4));}
};
using CompanionStock=std::map<unsigned,CompanionGear>;
namespace recruitment {
struct Cast { std::string actor,clip; };
inline Cast& casting(){
    static thread_local Cast current;
    return current;
}
inline thread_local float castTime{};
inline void stop(){casting().actor.clear();casting().clip.clear();castTime=0;}
}
}
