#pragma once

#include "core/characters/actor_manager_combat_prepare.h"
#include "core/combat/combat_start_ready_owner.h"

#include <cstdint>
#include <memory>

namespace pal4::portable {
class ObjectMemory;

// Services used by the original ActorManagerCombatPrepare algorithm. Settings,
// effect handles, text tokens and RNG must resolve through actual platform
// owners; there are no default or success-returning implementations.
class ICombatPrepareServices {
public:
    virtual ~ICombatPrepareServices() = default;
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t ReadCombatWord(std::uint32_t offset) = 0;
    [[nodiscard]] virtual pal4::ActorManagerEffectHandle CreateEffect(
        std::uint32_t manager, std::uint32_t name, std::uint32_t position,
        std::uint32_t mode, std::uint32_t flags) = 0;
    virtual void ResetTemporaryEffect(pal4::ActorManagerEffectHandle&) = 0;
    [[nodiscard]] virtual std::uint32_t CreateText(std::uint32_t literal) = 0;
    virtual void ReleaseText(std::uint32_t text) = 0;
    [[nodiscard]] virtual std::uint32_t RandomIndex(std::uint32_t count) = 0;
    [[nodiscard]] virtual bool EffectStillActive(pal4::ActorManagerEffectHandle handle) = 0;
};

// Mode-1 combat_prepare consumer. It owns scalar payload tokens and executes
// the original shared ActorManagerCombatPrepare algorithm synchronously.
// The required combat_start mode-3 subscription belongs to SystemManager.
// The original mode-1 start callback is empty and is not a readiness gate.
class CombatPrepareEventOwner final : public ICombatPreparePayloadOwner {
public:
    CombatPrepareEventOwner(std::uint32_t logical_combat_system,
        std::uint32_t logical_actor_manager, std::uint32_t logical_router,
        CombatSystemFrameState&, pal4::NativeScriptEventRouter&,
        std::uint32_t combat_start_subscription, ICombatPrepareServices&);
    ~CombatPrepareEventOwner() override;
    CombatPrepareEventOwner(const CombatPrepareEventOwner&) = delete;
    CombatPrepareEventOwner& operator=(const CombatPrepareEventOwner&) = delete;

    // Call from the actual effect owner before emitting the generic effect_end.
    // Only the retained matching handle with a zero count starts combat.
    bool EffectEnded(pal4::ActorManagerEffectHandle handle, std::uint32_t count);
    // Bind the actual 400-byte manager image before publishing any payloads.
    void BindManagerStorage(ObjectMemory&);
    void Close();
    [[nodiscard]] std::uint32_t Subscription() const noexcept override;
    [[nodiscard]] pal4::NativeScriptEventRouter& Router() noexcept override;
    [[nodiscard]] std::uint32_t Publish(std::int32_t start_type) override;
    void Release(std::uint32_t token) override;
    // The mode-3 SystemManager prepare callback reads the same signed
    // StartType word as the mode-1 callback, through this logical token.
    [[nodiscard]] std::int32_t ResolveStartType(std::uint32_t token) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
