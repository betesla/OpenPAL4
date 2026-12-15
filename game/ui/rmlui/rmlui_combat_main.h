#pragma once

#include "rmlui_combat_pages.h"
#include <memory>

class ChapterCombatPlayerReady;
class ChapterUiFrameManager;
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatBattleSession;
class ChapterCombatSystemOwner;
class CombatStartOwner;
}

namespace pal4::sdl_game {
// Staged owner. Its roster, battle, input frames and pages remain live until
// Close releases the original Main event subscriptions and input record.
class RmlCombatMain final {
public:
    RmlCombatMain(RmlCombatPages&,::ChapterUiFrameManager&,std::uint32_t console,
        portable::ChapterCombatSystemOwner&,portable::CombatStartOwner&,
        portable::ChapterCombatBattleSession&,::ChapterCombatPlayerReady&,NativeScriptEventRouter&);
    ~RmlCombatMain();
    RmlCombatMain(const RmlCombatMain&)=delete;
    RmlCombatMain& operator=(const RmlCombatMain&)=delete;
    void SetVisible(bool);
    bool Key(std::uint32_t);
    bool Pointer(const portable::ControlPointerEvent&);
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
