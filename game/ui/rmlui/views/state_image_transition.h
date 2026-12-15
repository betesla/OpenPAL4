#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace pal4::rmlui::detail {
// A mixture of four premultiplied RGBA frames. Retargeting keeps the exact
// visible mixture instead of restarting from the previous state endpoint.
class StateImageTransition {
    std::array<float,4> from_{1,0,0,0};
    unsigned target_{};double started_{};bool initialized_{};
public:
    std::array<float,4> Weights(double now,double duration) const {
        if(!initialized_)return from_;
        const float t=duration<=0?1.f:float(std::clamp((now-started_)/duration,0.,1.));
        const float w=t*t*(3-2*t);auto result=from_;
        for(auto& value:result)value*=1-w;result[target_]+=w;return result;
    }
    void Target(unsigned state,double now,double duration){
        if(state>=4||!std::isfinite(now)||!std::isfinite(duration)||duration<0)
            throw std::invalid_argument("invalid state image transition");
        if(!initialized_){from_={};from_[state]=1;target_=state;started_=now;initialized_=true;}
        else if(state!=target_){from_=Weights(now,duration);target_=state;started_=now;}
    }
};
inline void BlendStateImages(const std::array<std::span<const std::uint8_t>,4>& frames,
                            const std::array<float,4>& weights,std::span<std::uint8_t> output){
    std::array<unsigned,4> fixed{};unsigned total{};
    for(unsigned i=0;i<4;++i){if(frames[i].size()!=output.size())throw std::invalid_argument("state image dimensions differ");
        fixed[i]=unsigned(std::clamp(std::lround(weights[i]*65536),0l,65536l));total+=fixed[i];}
    if(total<65532||total>65540)throw std::invalid_argument("state image weights do not sum to one");
    const auto largest=unsigned(std::max_element(fixed.begin(),fixed.end())-fixed.begin());
    fixed[largest]=unsigned(int(fixed[largest])+65536-int(total));
    std::fill(output.begin(),output.end(),std::uint8_t{});
    for(std::size_t p=0;p<output.size();++p){unsigned value=32768;
        for(unsigned i=0;i<4;++i)if(fixed[i])value+=unsigned(frames[i][p])*fixed[i];
        output[p]=std::uint8_t(value>>16);}
}
}
