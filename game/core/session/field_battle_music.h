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

    // combat_over: only 1 opens rewards. Escape (2) shares the victory track
    // name, so decide here, before the original cue is translated to a filename.
    bool OnResult(std::uint32_t result,auto&& restore){
        if(result!=1u || phase_==Phase::inactive)return false;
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
