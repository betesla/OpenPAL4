#pragma once
#include "sdl_gamepad.h"
#include <algorithm>
#include <cmath>

namespace pal4::sdl_game {
// Both boards charge by the move. Sample even while hidden so a held stick
// cannot spend a step on entry, and require recentering after each direction.
class PuzzleDirection {
public:
    struct Step { int x{},y{}; };
    Step Sample(const SemanticGamepadFrame& pad){
        const bool dpad=pad.up || pad.down || pad.left || pad.right;
        const auto magnitude=std::max(std::abs(pad.x),std::abs(pad.y));
        const bool wasHeld=held_;
        held_=dpad || magnitude>(wasHeld?.3f:.5f);
        if(wasHeld || !held_)return {};
        if(dpad){
            const int dy=int(pad.down)-int(pad.up);
            return {dy?0:int(pad.right)-int(pad.left),dy};
        }
        if(std::abs(pad.x)>std::abs(pad.y))return {pad.x>0?1:-1,0};
        return {0,pad.y>0?-1:1};
    }
private:
    bool held_{};
};
}
