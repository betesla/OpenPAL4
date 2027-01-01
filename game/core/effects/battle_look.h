#pragma once
// Temporary presentation of one combat and only its explicitly emitted effects.
// Never modify particle simulation, replay data, camera ownership or a saved pose.
#include "core/effects/render_device.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace pal4::portable {
class CombatCameraProvider;
class EffectDialog;
class EffectPlayback;
struct ParticleStyle {
    unsigned density{100},opacity{100};
    bool native()const noexcept{return density==100 && opacity==100;}
    // A deterministic prefix-preserving sample, retaining isolated key sprites.
    bool keep(std::size_t i)const noexcept {return (i*73u)%100u<density;}
    template<class Sprites>void select(Sprites& sprites,std::size_t& offset,bool additive)const{
        std::size_t n=0;
        for(std::size_t i=0;i<sprites.size();++i){
            if(!keep(offset++))continue;
            if(n!=i)sprites[n]=sprites[i];
            auto& color=sprites[n++].color;
            for(unsigned c=additive?0:3;c<4;++c)
                color[c]=static_cast<std::uint8_t>((unsigned(color[c])*opacity+50u)/100u);
        }
        sprites.resize(n);
    }
    template<class Packet>void vertices(Packet& packet,bool additive)const{
        if(packet.draws.size()!=1 || packet.draws[0].first!=0 ||
           packet.draws[0].count%6 || packet.draws[0].count>packet.vertices.size())return;
        unsigned n=0;
        for(unsigned i=0;i<packet.draws[0].count;i+=6)if(keep(i/6)){
            for(unsigned j=0;j<6;++j){
                if(n!=i+j)packet.vertices[n]=packet.vertices[i+j];
                auto& vertex=packet.vertices[n++];
                for(unsigned c=additive?0:3;c<4;++c)vertex.color[c]*=float(opacity)*.01f;
            }
        }
        packet.draws[0].count=n;
    }
};

struct CombatPulse {
    float elapsed{},seconds{},yaw{},back{},shake{};
    bool active()const noexcept{return seconds>0 && elapsed<seconds;}
    void advance(float dt)noexcept{if(active())elapsed+=std::max(0.f,dt);}
    RenderCamera sample(RenderCamera c)const noexcept{
        if(!active() || c.projection!=RenderProjection::perspective)return c;
        const float t=elapsed/seconds;
        const float envelope=std::sin(t*3.14159265f);
        const float angle=yaw*envelope*.01745329252f;
        const float a=std::sin(angle),b=std::cos(angle);
        const float j=shake*envelope*std::sin(elapsed*58.f);
        for(unsigned i=0;i<3;++i){
            const float r=c.right[i],f=c.at[i];
            c.eye[i]+=r*j-f*back*envelope;
            c.right[i]=b*r-a*f;
            c.at[i]=a*r+b*f;
        }
        return c;
    }
    static std::array<float,16> matrix(const RenderCamera& c)noexcept{
        const auto n=c.nearPlane,f=c.farPlane;
        std::array<float,16> m{};
        for(unsigned i=0;i<3;++i){
            m[4*i]=-c.right[i]/c.viewWindow[0];
            m[4*i+1]=c.up[i]/c.viewWindow[1];
            m[4*i+2]=c.at[i]*(f+n)/(f-n);
            m[4*i+3]=c.at[i];
            for(unsigned k=0;k<4;++k)m[12+k]-=m[4*i+k]*c.eye[i];
        }
        m[14]-=2*f*n/(f-n);
        return m;
    }
};
struct BattleLook {
    const CombatCameraProvider* owner{};
    const EffectPlayback* playback{};
    CombatPulse camera;
    std::function<ParticleStyle(const EffectDialog&)> style;
};
inline thread_local const BattleLook* battleLook{};
} // namespace pal4::portable
