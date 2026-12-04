#pragma once

#include "core/combat/combat_start_ready_owner.h"
#include "core/combat/combat_target_input_owner.h"

#include <array>
#include <cstdint>
#include <functional>

namespace pal4 {
class ICombatSystemStartRenderRuntime;
}

namespace pal4::portable {

struct CombatPointerRayInput {
    std::array<float, 2> normalized_screen{};
    std::array<float, 3> ray_start{};
    std::array<float, 3> ray_end{};
};

// Platform input composition must deliver pointer updates with a ray computed
// from the active CombatCamera. Delivery is synchronous on the Combat owner
// thread, or queued by the host until that camera is active.
class ICombatPointerCommandDispatchHook {
public:
    using Callback = std::function<std::uint32_t(const CombatPointerRayInput&)>;
    virtual ~ICombatPointerCommandDispatchHook() = default;
    // Capability/owner availability, remains true after Install until retired.
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    virtual void Install(Callback) = 0;
    [[nodiscard]] virtual bool Installed() const noexcept = 0;
    virtual void Uninstall() = 0;
};

// Narrow seam lets the callback lifecycle be tested independently while the
// production adapter below delegates to the real CombatTargetInputOwner.
class ICombatStartHoverInputOwner {
public:
    virtual ~ICombatStartHoverInputOwner() = default;
    // Capability/owner availability, remains true after Install until closed.
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    virtual void Install() = 0;
    [[nodiscard]] virtual bool Installed() const noexcept = 0;
    virtual void Close() = 0;
    [[nodiscard]] virtual std::uint32_t DispatchHover(
        const CombatPointerRayInput&) = 0;
};

class CombatTargetHoverInputOwner final : public ICombatStartHoverInputOwner {
public:
    CombatTargetHoverInputOwner(CombatTargetInputOwner&,
                                pal4::ICombatSystemStartRenderRuntime&);
    ~CombatTargetHoverInputOwner() override;
    CombatTargetHoverInputOwner(const CombatTargetHoverInputOwner&) = delete;
    CombatTargetHoverInputOwner& operator=(const CombatTargetHoverInputOwner&) = delete;

    [[nodiscard]] bool Available() const noexcept override;
    void Install() override;
    [[nodiscard]] bool Installed() const noexcept override;
    void Close() override;
    [[nodiscard]] std::uint32_t DispatchHover(
        const CombatPointerRayInput&) override;

private:
    CombatTargetInputOwner& target_;
    pal4::ICombatSystemStartRenderRuntime& render_callback_;
    bool closed_{};
};

// Implements the Ready-owner callback contract by coupling the shared combat
// render callback installation to a real platform pointer/ray dispatch hook.
// It owns no target/camera/renderer resources; Close must precede their retirement.
class CombatStartInputCallbackProvider final : public ICombatStartInputCallback {
public:
    CombatStartInputCallbackProvider(ICombatStartHoverInputOwner&,
                                     ICombatPointerCommandDispatchHook&);
    ~CombatStartInputCallbackProvider() override;
    CombatStartInputCallbackProvider(const CombatStartInputCallbackProvider&) = delete;
    CombatStartInputCallbackProvider& operator=(const CombatStartInputCallbackProvider&) = delete;

    [[nodiscard]] bool Available() const noexcept override;
    void Install() override;
    [[nodiscard]] bool Installed() const noexcept override;
    void Close();

private:
    [[nodiscard]] std::uint32_t Dispatch(const CombatPointerRayInput&);
    void RollbackInstall();

    ICombatStartHoverInputOwner& hover_;
    ICombatPointerCommandDispatchHook& hook_;
    bool installing_{};
    bool installed_{};
    bool dispatching_{};
    bool closed_{};
};

}  // namespace pal4::portable
