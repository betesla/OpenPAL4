#pragma once
#include "media/media.h"

namespace pal4::portable {
// One monster handoff owns this state until the retained monsters are cleared.
// A missing seek position is not evidence that a fight was scripted.
class FieldBattleMusic {
public:
    void Begin(bool enabled,const MediaServices* media){
        phase_=enabled && media ? Phase::fighting : Phase::inactive;
        bookmark_=phase_==Phase::fighting ? media->CaptureFieldMusic() : MusicBookmark{};
    }

    // Only a quick field victory may resume during rewards. Normal battles
    // play WA15 through settlement and consume the same bookmark on return.
    // Escape (2) shares WA15, so decide before translating the cue to a name.
    bool OnResult(std::uint32_t result,bool quick,auto&& restore){
        if(!quick || result!=1u || phase_==Phase::inactive)return false;
        if(phase_==Phase::fighting){
            restore(bookmark_);
            phase_=Phase::resumed;
        }
        return true;
    }

    void OnReturn(auto&& restore) const{
        if(phase_!=Phase::resumed)restore(bookmark_);
    }
private:
    enum class Phase {inactive,fighting,resumed};
    Phase phase_{};
    MusicBookmark bookmark_;
};
}
