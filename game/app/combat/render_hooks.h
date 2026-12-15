#pragma once
#include "core/combat/render_platform.h"
#include <memory>
#include <functional>

class ChapterCombatUi;class ChapterCombatConsoleVisuals;
namespace pal4 {class RandomNumberGenerator;class NativeScriptEventRouter;class ICombatSystemUiRuntime;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class RenderBackend;class CombatCameraProvider;
class EffectGroupRenderer;class ChapterCombatQuickEnd;
}
namespace pal4::sdl_game {
class ChapterCombatEffects;class ChapterCombatUpdatePlatform;class ChapterCombatPlatform;
class ChapterCombatInput;class ChapterCombatSystemEnd;
struct CombatRenderUiServices {
    ICombatSystemUiRuntime& systemUi;
    std::function<void()> renderUi;
    std::function<bool()> externalConsoleQueueBound;
    std::function<void()> renderConsole;
};
// Application frame owner. Late bindings borrow the real roster-dependent
// owners; they are removed only after the last Combat frame has returned.
class ChapterCombatRenderHooksOwner final {
public:
    ChapterCombatRenderHooksOwner(portable::ChapterCombatSystemOwner&,portable::RenderBackend&,
        portable::CombatCameraProvider&,ChapterCombatEffects&,portable::EffectGroupRenderer&,
        CombatRenderUiServices,RandomNumberGenerator&,NativeScriptEventRouter&);
    ~ChapterCombatRenderHooksOwner();
    portable::ChapterCombatRenderHooks Hooks();
    void SetElapsed(float);
    void BindPlatform(ChapterCombatPlatform&);
    void BindInput(ChapterCombatInput&);
    void BindEnd(ChapterCombatSystemEnd&);
    void UnbindEnd(ChapterCombatSystemEnd&);
    void BindQuickEnd(portable::ChapterCombatQuickEnd&);
    void UnbindQuickEnd(portable::ChapterCombatQuickEnd&);
    void ReleaseBattle();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
