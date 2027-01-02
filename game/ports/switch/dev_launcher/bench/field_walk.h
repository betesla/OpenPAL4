#pragma once
#include "launcher/core/integrity/data_sha256.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::switch_game::bench {
// Real controller inputs only. Progress is credited by the just-composed
// scene's position and camera, never by the time spent requesting a turn.
class FieldWalk {
    using Vec=std::array<float,3>;
    enum Phase { Warm, Travel, Settle, Sweep, Done };
    static constexpr double circle=2*std::numbers::pi;
    static constexpr unsigned bins=24;
    struct Target {
        float x{},z{};
        bool hold{};
        std::uint64_t reached{},begin{},end{};
        double yaw{};
        unsigned seen{};
    };
    struct Sample {
        std::uint64_t tick;
        Vec position,forward;
        float x,y,rx;
        unsigned index;
        Phase phase;
    };
    std::vector<Target> route_;
    std::vector<Sample> samples_;
    std::string digest_;
    unsigned target_{},holds_{},turns_{},moving_{};
    Phase phase_=Warm;
    float lx_{},ly_{};
    double movingYaw_{};
    Vec anchor_{};
    static float Distance(const Target& t,const Vec& p) {
        return std::hypot(t.x-p[0],t.z-p[2]);
    }
    void Next(std::uint64_t now) {
        route_[target_].end=now;
        if (target_+1==route_.size()) phase_=Done;
        else {++target_;phase_=Travel;}
    }
public:
    static constexpr std::size_t maxBytes=16384;
    void Load(const std::string& bytes) {
        if (bytes.empty() || bytes.size()>maxBytes || !route_.empty())
            throw std::runtime_error("invalid walk route size");
        std::istringstream in(bytes);
        for (std::string line;std::getline(in,line);) {
            std::istringstream row(line);
            std::string flag,extra;
            Target t;
            if (route_.size()>=128 || line.size()>96 || !(row>>t.x>>t.z>>flag) || row>>extra ||
                !std::isfinite(t.x) || !std::isfinite(t.z) || std::abs(t.x)>100000 || std::abs(t.z)>100000 ||
                (flag!="0" && flag!="1"))
                throw std::runtime_error("invalid walk waypoint");
            t.hold=flag=="1";
            if (t.hold) ++holds_;
            route_.push_back(t);
        }
        if (!in.eof() || route_.size()<2 || !holds_) throw std::runtime_error("missing walk route or sweep");
        launcher::DataSha256 hash;
        hash.Update(bytes.data(),bytes.size());
        digest_=hash.Finish();
        samples_.reserve(65536);
    }

    void Steer(const Vec& p,const Vec& right,const Vec& forward,float& x,float& y) {
        x=y=lx_=ly_=0;
        if (phase_!=Travel) return;
        const auto& t=route_[target_];
        if (Distance(t,p)<=14.f) return;
        const float dx=t.x-p[0],dz=t.z-p[2];
        const float det=forward[0]*right[2]-right[0]*forward[2];
        if (std::abs(det)<1e-5f) throw std::runtime_error("degenerate walk camera");
        const float a=(dx*forward[2]-dz*forward[0])/det;
        const float b=(dx*right[2]-dz*right[0])/det;
        const float norm=std::hypot(a,b);
        if (!std::isfinite(norm) || norm<=0) throw std::runtime_error("invalid walk stick");
        x=lx_=a/norm;
        y=ly_=b/norm;
    }
    float Camera() const noexcept {
        return phase_==Travel ? .36f : phase_==Sweep ? 18000.f/32767.f : 0.f;
    }
    float Tilt(std::string_view mode) const noexcept {
        if(phase_!=Warm || samples_.size()<20 || samples_.size()>=90)return 0;
        // Only drive the real right stick during warmup; don't force a pose.
        const auto y=samples_.back().forward[1];
        return (mode=="walklow" && y<-.235f) || (mode=="walkflat" && y<-.04f) ? 1.f : 0.f;
    }
    void Observe(std::uint64_t now,std::uint64_t hz,const Vec& p,const Vec& forward) {
        if (route_.empty() || !hz || samples_.size()>=65536 || (!samples_.empty() && now<=samples_.back().tick))
            throw std::runtime_error("invalid walk sample range");
        for (int i=0;i<3;++i)
            if (!std::isfinite(p[i]) || !std::isfinite(forward[i])) throw std::runtime_error("invalid walk pose");
        if (std::hypot(forward[0],forward[2])<1e-4f) throw std::runtime_error("vertical walk camera");
        auto& t=route_[target_];
        if (samples_.empty() && Distance(t,p)>45) throw std::runtime_error("wrong walk start");
        double delta{};
        if (!samples_.empty()) {
            const auto& f=samples_.back().forward;
            delta=std::atan2(forward[0]*f[2]-forward[2]*f[0],forward[0]*f[0]+forward[2]*f[2]);
        }
        samples_.push_back({now,p,forward,lx_,ly_,Camera(),target_,phase_});
        switch (phase_) {
        case Warm:
            if (now-samples_.front().tick<5*hz) return;
            if (Distance(t,p)>45) throw std::runtime_error("moved during walk warm-up");
            break;
        case Travel:
            if (lx_!=0 || ly_!=0) {++moving_;movingYaw_+=delta;}
            if (Distance(t,p)>14.f) return;
            break;
        case Settle:
            if (now-t.reached<hz/3) return;
            if (Distance(t,p)>(target_?22.f:45.f)) throw std::runtime_error("walk missed stop");
            phase_=Sweep;
            t.begin=now;
            anchor_=p;
            return;
        case Sweep: {
            if (std::hypot(p[0]-anchor_[0],p[2]-anchor_[2])>3.f || std::abs(delta)>.24)
                throw std::runtime_error("unstable walk sweep");
            const double heading=std::atan2(double(forward[0]),double(forward[2]));
            const unsigned bin=unsigned((heading+std::numbers::pi)*bins/circle)%bins;
            t.seen|=1u<<bin;
            t.yaw+=delta;
            if (std::abs(t.yaw)>=circle && t.seen==(1u<<bins)-1) {
                ++turns_;
                Next(now);
            }
            return;
        }
        case Done: return;
        }
        t.reached=now;
        if (t.hold) phase_=Settle;
        else Next(now);
    }
    void Trace(std::ostream& out) const {
        std::ostringstream lines;
        lines<<std::setprecision(9);
        for (std::size_t i=0;i<route_.size();++i) {
            const auto& t=route_[i];
            lines<<"walk_target "<<i<<' '<<t.x<<' '<<t.z<<' '<<t.hold<<' '<<t.reached<<' '<<t.begin<<' '
                 <<t.end<<' '<<t.yaw<<' '<<std::popcount(t.seen)<<'\n';
        }
        for (const auto& s:samples_) {
            lines<<"walk_point "<<s.tick<<' '<<s.index<<' '<<s.phase;
            for (float x:s.position) lines<<' '<<x;
            for (float x:s.forward) lines<<' '<<x;
            lines<<' '<<s.x<<' '<<s.y<<' '<<s.rx<<'\n';
            if (lines.view().size()>=65536) {out<<lines.view();lines.str("");}
        }
        out<<lines.view()<<std::flush;
        if (!out) throw std::runtime_error("cannot write walk trace");
    }
    void Report(std::ostream& out,std::uint64_t verified,std::string_view mode="walk") const {
        if (phase_!=Done || turns_!=holds_ || samples_.size()!=verified || !moving_ || std::abs(movingYaw_)<.05)
            throw std::runtime_error("incomplete walk route at target "+std::to_string(target_));
        double minimum=90,maximum=-90;
        for(const auto& s:samples_)if(s.phase!=Warm && s.phase!=Done){
            const auto pitch=std::atan2(-double(s.forward[1]),std::hypot(double(s.forward[0]),double(s.forward[2])))*180/std::numbers::pi;
            if(pitch<minimum)minimum=pitch;
            if(pitch>maximum)maximum=pitch;
        }
        if(minimum>maximum || (mode=="walklow" && (minimum<6 || maximum>16)) ||
           (mode=="walkflat" && (minimum< -5 || maximum>5)))
            throw std::runtime_error("walk camera did not hold requested tilt");
        out<<"walk_route targets="<<route_.size()<<" turns="<<turns_<<" holds="<<holds_
           <<" pitch_min="<<minimum<<" pitch_max="<<maximum
           <<" moving="<<moving_<<" walk_rad="<<movingYaw_<<" samples="<<samples_.size()
           <<" finish="<<route_.back().end<<" route_sha256="<<digest_<<'\n';
    }
};
} // namespace pal4::switch_game::bench
