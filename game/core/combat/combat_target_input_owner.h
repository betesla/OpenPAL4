#pragma once

#include "core/characters/actor_manager_target_selection_controller.h"
#include "core/combat/combat_system_render_callback.h"
#include "core/combat/combat_actor_registry.h"

#include <array>
#include <cstdint>
#include <memory>

namespace pal4 {
class ICombatSystemStartRenderRuntime;
class NativeScriptEventRouter;
}

namespace pal4::portable {
class CombatCameraProvider;
class CombatSceneRender;
class CombatStageEntry;

// The registered state owner supplies the actual input gate. Mouse coordinates
// are normalized screen coordinates and the ray is produced by the selected
// camera/input platform; this owner never reconstructs a native camera pointer.
class ICombatTargetInputState {
public:
    virtual ~ICombatTargetInputState() = default;
    [[nodiscard]] virtual bool InputEnabled() const = 0;
};

// Portable 53C500 hover path. It scans the real Combat stage lists, resolves
// actor IDs through CombatActorRegistry, and sends router payloads as logical
// actor IDs. All borrowed owners must outlive this object.
class CombatTargetInputOwner final {
public:
    CombatTargetInputOwner(std::uint32_t logical_combat_system,
        CombatActorRegistry&, CombatStageEntry&, CombatSceneRender&,
        CombatCameraProvider&, NativeScriptEventRouter&,
        ICombatTargetInputState&);
    ~CombatTargetInputOwner();
    CombatTargetInputOwner(const CombatTargetInputOwner&) = delete;
    CombatTargetInputOwner& operator=(const CombatTargetInputOwner&) = delete;

    // Called only after the actual platform callback slot is available. Uses
    // the shared 5756D0 callback installation algorithm.
    void Install(ICombatSystemStartRenderRuntime&);
    void Close();
    // Dispatch one pointer update through RenderSystemFunctionDispatcher and
    // CombatSystemRenderCallback. The line must be the active camera's world ray.
    [[nodiscard]] std::uint32_t DispatchHover(
        std::array<float, 2> normalized_screen,
        std::array<float, 3> ray_start,
        std::array<float, 3> ray_end);
    [[nodiscard]] std::uint32_t CurrentTipsActor() const noexcept;
    [[nodiscard]] bool Installed() const noexcept;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
