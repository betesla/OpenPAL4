#pragma once
#include "core/combat/combat_start_ready_owner.h"
#include <memory>
struct SDL_Window;
namespace pal4 {class NativeScriptEventRouter;class ICombatSystemStartRenderRuntime;}
namespace pal4::sdl_game {class SdlCombatPointerCommandDispatchHook;}
namespace pal4::portable {
class CombatEndOriginalGraphics;class ChapterCombatSystemOwner;class CombatStartOwner;
class CombatStartInputCallbackProvider;
// Binds the real stage-dependent SDL input during the original Ready tail.
class CombatStartOriginalInput final:public ICombatStartInputCallback {
public:
    CombatStartOriginalInput(ChapterCombatSystemOwner&,CombatEndOriginalGraphics&,NativeScriptEventRouter&);
    ~CombatStartOriginalInput() override;
    void BindStart(CombatStartOwner&);
    [[nodiscard]] bool Available() const noexcept override;
    void Install() override;
    [[nodiscard]] bool Installed() const noexcept override;
    void Close();
    void VerifyPointerDispatch();
    void VerifyPointerRetired();
    [[nodiscard]] CombatStartInputCallbackProvider& Provider();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
