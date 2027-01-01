#pragma once
#include "render/directional_light.h"
#include <array>
#include <cmath>

namespace pal4::portable {
class EffectPlayback;
namespace points {
using Vec=std::array<float,3>;
struct Lamp {
    Vec position{},color{1,1,1};
    float radius=300, power=1, emitter=0, shadow=1;
    unsigned samples=1;
    bool valid()const noexcept {
        for(float x:position)if(!(std::abs(x)<=1.e7f))return false;
        for(float x:color)if(!(x>=0 && x<=4))return false;
        return radius>=1 && radius<=1.e5f && power>=0 && power<=16 &&
               emitter>=0 && emitter<=radius*.5f && shadow>=0 && shadow<=1 &&
               samples>=1 && samples<=4;
    }
};
struct Packet {
    // Reuse the device capability/budget knobs. No sun is implicitly enabled.
    DirectionalLight device{};
    std::array<Lamp,4> lights{};
    unsigned count{},rays{};
    bool append(Lamp value)noexcept{
        if(!value.valid() || count>=lights.size())return false;
        if(value.power==0)return true;
        if(!value.emitter)value.samples=1;
        const unsigned cost=value.shadow>0?value.samples:0;
        if(rays+cost>8)return false;
        rays+=cost;
        lights[count++]=value;
        return true;
    }
};
inline thread_local const Packet* current{};
inline const Packet* live()noexcept{return current&&current->count?current:nullptr;}
inline bool wantsQuery(const Packet* p)noexcept {
    return p && p->device.mode==DirectionalLight::Mode::query;
}
// Same lifetime as the battle. Handles and native pointers never cross the VM.
inline thread_local EffectPlayback* fight{};
struct Fight {
    EffectPlayback* previous=fight;
    explicit Fight(EffectPlayback& playback)noexcept{fight=&playback;}
    ~Fight(){fight=previous;}
    Fight(const Fight&)=delete;
};
}
}
