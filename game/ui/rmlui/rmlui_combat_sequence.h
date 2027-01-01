#pragma once

#include "core/combat/native_combat_sequence.h"
#include "ui/game/dialog_assets.h"

namespace pal4 {class DialogManagerState;}
namespace pal4::portable {class CombatStartOwner;class ControlPageView;}
namespace pal4::sdl_game {

class RmlCombatSequence final {
public:
    RmlCombatSequence(portable::ControlPageView&,portable::UiReader);
    void Refresh(portable::CombatStartOwner&,const DialogManagerState&);
    void Refresh(const NativeCombatSequence&,std::uint32_t display_mode);
private:
    void EnsureExtendedHud();
    portable::ControlPageView& view_;
    portable::DialogAssets assets_;
    std::map<std::string,portable::UiImage,std::less<>> images_;
    bool extended_{};
};

}
