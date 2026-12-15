#pragma once
#include "core/combat/combat_start_ready_owner.h"
#include <memory>
#include <functional>

namespace pal4 { class NativeScriptEventRouter; class ICombatSystemStartRenderRuntime; }
namespace pal4::portable {
class ChapterCombatSystemOwner; class CombatStartOwner; class CombatSceneRender;
class CombatCameraProvider; class CombatStartInputCallbackProvider;
}
namespace pal4::sdl_game {
class CombatCallbackSlot;
// The System, stage, renderer, camera, callback slot and dispatch outlive this owner.
class ChapterCombatInput final : public portable::ICombatStartInputCallback {
public:
    ChapterCombatInput(portable::ChapterCombatSystemOwner&,portable::CombatStartOwner&,
        portable::CombatSceneRender&,portable::CombatCameraProvider&,
        CombatCallbackSlot&,std::function<bool()>,NativeScriptEventRouter&);
    ~ChapterCombatInput() override;
    bool Available() const noexcept override;
    bool Installed() const noexcept override;
    void Install() override;
    void Close();
    bool DispatchPending();
    portable::CombatStartInputCallbackProvider& Provider();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
