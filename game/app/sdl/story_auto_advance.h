#pragma once
#include "ui/game/dialog.h"
#include <algorithm>

namespace pal4::sdl_game {
// Automatic speed never synthesizes a held pointer or bypasses the cutscene gate.
constexpr bool StoryPanelFastForward(bool available, bool held, bool advance, bool autoSpeed) {
    return available && (held || (advance && autoSpeed));
}

// Use foreground game time, not time spent paused or in a modal window.
class StoryAutoAdvance {
    portable::DialogPageStatus current_{};
    float elapsed_{};
    bool sent_{};
public:
    void Reset() { *this={}; }
    bool Update(const portable::DialogPageStatus& page, bool speaking, float dt) {
        if(!page.finished){Reset();return false;}
        if(!current_.finished || current_.generation!=page.generation ||
           current_.id!=page.id || current_.page!=page.page){
            Reset();
            current_=page;
        }
        if(sent_)return false;
        elapsed_+=dt;
        // A single recording can span multiple pages. Only closing the last
        // page stops the sample, so let the preceding pages turn while it plays.
        const float delay=1.1f+0.035f*std::min(page.length,60u);
        if(elapsed_<delay || (page.last && speaking))return false;
        sent_=true;
        return true;
    }
};
}
