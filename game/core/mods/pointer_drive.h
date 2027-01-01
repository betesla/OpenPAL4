#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace pal4::mods::steering {
// Normalised polar gesture policy; device ownership and scene state stay outside.
struct Policy {
    float centerX{},centerY{},width{},height{},tangent{},deadX{},ahead{};
    float dragDegrees{},dragLimit{},clickRate{},holdRate{},tapThreshold{},holdThreshold{};
    unsigned wait{},slop{};
    std::array<std::array<float,4>,8> mask{};
    unsigned count{};
    bool accepts(float x,float y) const {
        if(!(x>=0 && x<=1 && y>=0 && y<=1))return false;
        for(unsigned i=0;i<count;++i){
            const auto& b=mask[i];
            if(x>=b[0] && x<=b[2] && y>=b[1] && y<=b[3])return false;
        }
        return true;
    }
    float aim(float x,float y) const {
        const auto h=std::clamp((x-centerX)/width,-1.6f,1.6f);
        const auto v=std::clamp((centerY-y)/height,-1.6f,1.6f);
        if(std::abs(h)<deadX && v>ahead)return 0;
        return std::atan2(h*tangent,v)*57.295779513f;
    }
};
struct Gesture {
    enum Phase { idle,armed,turn,drive } phase{};
    std::uint64_t start{};
    float remaining{},travel{},delta{};
    bool begin(const Policy& p,float x,float y,std::uint64_t now){
        if(!p.accepts(x,y))return false;
        *this={armed,now,p.aim(x,y),0,0};return true;
    }
    void move(const Policy& p,float dx){
        if(!std::isfinite(dx))return;
        if(phase==armed)travel+=std::abs(dx);
        if(phase==drive && dx!=0){
            remaining=0;
            delta=std::clamp(delta+dx,-p.dragLimit,p.dragLimit);
        }
    }
    void release(const Policy& p){
        if(phase==armed && travel<p.slop && std::abs(remaining)>p.tapThreshold)phase=turn;
        else phase=idle;
    }
    float advance(const Policy& p,std::uint64_t now,float seconds){
        if(phase==armed && now-start>p.wait){
            phase=drive;
            if(std::abs(remaining)<=p.holdThreshold)remaining=0;
        }
        if(phase!=drive && phase!=turn)return 0;
        const float limit=(phase==drive?p.holdRate:p.clickRate)*std::clamp(seconds,0.f,.1f);
        const auto step=std::clamp(remaining,-limit,limit);
        remaining-=step;
        if(phase==turn && !remaining)phase=idle;
        const float degrees=step+delta*p.dragDegrees;
        delta=0;return degrees;
    }
};
}
