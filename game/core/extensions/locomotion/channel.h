#pragma once
#include <array>
#include <cstdint>
#include <span>
namespace pal4::portable {struct Actor;class PlayerRoster;}
namespace pal4::locomotor {
struct Channel {
    virtual ~Channel()=default;
    virtual float maximum(const portable::PlayerRoster&,std::uint32_t,float)noexcept=0;
    virtual bool decorate(std::uint32_t,const portable::Actor&,const std::array<float,16>&,std::span<std::array<float,16>>)noexcept=0;
};
inline thread_local Channel* active{};
inline thread_local std::uint32_t slot=~0u;
struct Slot {
    std::uint32_t saved=slot;
    explicit Slot(std::uint32_t player){slot=player;}
    ~Slot(){slot=saved;}
};
inline float limit(const portable::PlayerRoster& players,std::uint32_t index,float dt,std::uint32_t mode){
    return active && mode<=2?active->maximum(players,index,dt):0.f;
}
}
