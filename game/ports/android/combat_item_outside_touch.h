#pragma once

namespace pal4::android {
// Capture the entire gesture that starts on blank space: even a drag or a
// picker replacement must not leak its release to a battle command or actor.
class CombatItemOutsideTouch {
public:
    enum class Release { none, consumed, dismiss };
    bool Down(bool outside, float x, float y) noexcept {
        captured_ = canDismiss_ = outside;
        x_ = x;
        y_ = y;
        return captured_;
    }
    bool Move(bool outside, float x, float y) noexcept {
        if(!captured_)return false;
        const float dx=x-x_,dy=y-y_;
        if(!outside || dx*dx+dy*dy>tapSlop*tapSlop)canDismiss_=false;
        return true;
    }
    Release Up(bool outside, float x, float y) noexcept {
        if(!Move(outside,x,y))return Release::none;
        const auto result=canDismiss_?Release::dismiss:Release::consumed;
        Reset();
        return result;
    }
    bool Captured() const noexcept {return captured_;}
    void Invalidate() noexcept {canDismiss_=false;}
    void Reset() noexcept {captured_=canDismiss_=false;}
private:
    static constexpr float tapSlop=12.f; // responsive 800 x 600 design canvas
    float x_{},y_{};
    bool captured_{},canDismiss_{};
};
}
