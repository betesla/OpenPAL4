#pragma once
#include "touch_controls.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace pal4::sdl_game {
// The UI thread only posts SDL events. Page generations keep a delayed tap
// from opening another menu or confirming its first item on the game thread.
class AndroidVirtualPad {
public:
    enum class Page { hidden, field, combat, menu, combo, selector };
    AndroidVirtualPad();
    bool Enabled() const { return enabled_; }
    bool IsMenuInput(const SDL_Event& event) const {
        return enabled_ && event.type==eventType_ && page_==Page::menu && event.user.windowID==generation_;
    }
    void Sync(TouchControls& controls, Page page);
    bool Consume(SDL_Event& event,TouchControls& controls);
    int TakePage(){return std::exchange(systemPage_,-1);}
    bool TakeMap(){return std::exchange(map_,false);}
    bool TakeHelp(){return std::exchange(help_,false);}
    void LimitSpeed(float& x,float& y) const {
        // Keep analog deadzone and direction. PlanModernGamepad switches at
        // normalized .62/.88 after its deadzone, i.e. raw about .71/.91.
        if(!speed_)return;
        const float length=std::hypot(x,y),limit=speed_==1?.62f:.78f;
        if(length>limit){x*=limit/length;y*=limit/length;}
    }
private:
    bool enabled_{},jump_{},map_{},help_{};
    Page page_{Page::hidden};
    portable::InteractionHint hint_{};
    int systemPage_{-1},speed_{};
    std::uint32_t generation_{},eventType_{};
};
}
