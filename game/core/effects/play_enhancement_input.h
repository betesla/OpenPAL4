#pragma once
#include <cstdint>
namespace pal4 {
// Uses wall time, independent of the accelerated simulation clock.
class StorySpeedRamp final {
public:
    float Update(bool held,std::uint32_t now)noexcept{
        if(!held){held_=false;return 1.f;}
        if(!held_){held_=true;start_=now;}
        const auto seconds=static_cast<std::uint32_t>(now-start_)/1000u;
        return static_cast<float>(5u+(seconds<5u?seconds:5u));
    }
private:
    bool held_{};std::uint32_t start_{};
};
class PlayToggleKey final {
public:
    bool Update(bool down)noexcept{const bool press=down && !held_;held_=down;return press;}
private:
    bool held_{};
};
class StoryMouseHold final {
public:
    bool Update(bool eligible,bool down,std::uint32_t now)noexcept{
        if(!eligible || !down){held_=false;return false;}
        if(!held_){held_=true;start_=now;}
        return static_cast<std::uint32_t>(now-start_)>=300u;
    }
private:
    bool held_{};std::uint32_t start_{};
};
}
