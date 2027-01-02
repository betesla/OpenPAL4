#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace pal4::switch_game::bench {
// M19/1, lower save point. Clear the parapet before turning onto the
// staircase. Observe the actual climb, not just elapsed stick time.
class GateWalk {
    using Vec=std::array<float,3>;
    struct Target { float x,z; };
    static constexpr Target route[]={
        {12260,-15150},{12290,-15190},{12340,-15205},{12450,-15230},
        {12570,-15220},{12486,-14500},
        // Pass under the roof, then bear right onto the inner plaza.
        {12570,-14300},{12670,-14170},{12570,-14300},{12486,-14500}
    };
    struct Sample { std::uint64_t tick; Vec p; float x,y; unsigned target; };
    std::vector<Sample> samples_;
    unsigned target_{},ascents_{},descents_{};
public:
    void Input(std::uint64_t now,std::uint64_t hz,const Vec& p,const Vec& right,
               const Vec& forward,float& x,float& y) {
        if(samples_.empty()){
            if(std::hypot(p[0]-12236,p[2]+15087)>65 || std::abs(p[1]+2024)>10)
                throw std::runtime_error("not at lower gate save point");
            samples_.reserve(4096);
        }
        x=y=0;
        if(!hz || (!samples_.empty() && now<=samples_.back().tick) || samples_.size()>=4096)
            throw std::runtime_error("invalid gate sample range");
        if(!samples_.empty() && now-samples_.front().tick>=hz*2) {
            const auto t=route[target_];
            if(std::hypot(t.x-p[0],t.z-p[2])<18) {
                if(target_==7) {
                    if(p[1]<-1850) throw std::runtime_error("missed gate landing");
                    ++ascents_;
                } else if(target_==4 && ascents_>descents_) {
                    if(p[1]>-2010) throw std::runtime_error("missed gate foot");
                    ++descents_;
                }
                target_=target_==9 ? 4 : target_+1;
            }
            // Invert PlanModernGamepad's forward*y - right*x in XZ.
            const float dx=route[target_].x-p[0],dz=route[target_].z-p[2];
            const float det=forward[0]*right[2]-right[0]*forward[2];
            if(std::abs(det)<1e-5f) throw std::runtime_error("degenerate gate camera");
            x=(dx*forward[2]-dz*forward[0])/det;
            y=(dx*right[2]-dz*right[0])/det;
            const float norm=std::hypot(x,y);
            if(!std::isfinite(norm) || norm<=0) throw std::runtime_error("invalid gate stick");
            x/=norm;y/=norm;
        }
        samples_.push_back({now,p,x,y,target_});
    }
    void Trace(std::ostream& out) const {
        for(const auto& s:samples_)
            out<<"gate_point "<<s.tick<<' '<<s.target<<' '<<s.p[0]<<' '<<s.p[1]<<' '
               <<s.p[2]<<' '<<s.x<<' '<<s.y<<'\n';
    }
    void Report(std::ostream& out) const {
        if(!descents_) throw std::runtime_error("gate round trip incomplete");
        out<<"gate_walk ascents="<<ascents_<<" descents="<<descents_<<" samples="<<samples_.size()<<'\n';
    }
};
} // namespace pal4::switch_game::bench
