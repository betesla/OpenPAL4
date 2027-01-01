#pragma once

#include "core/combat/combat_normal_damage_calculator.h"
#include <memory>

namespace pal4 {
struct PhysicalInput;
// Transient, player-side modifiers. Never touch actor storage copied back
// to the official save. The owner clears this on chapter teardown.
inline thread_local int playerAttackOverlay{};

// One synchronous impact may visit several targets. A successful Begin pins
// its generation until End, including HP writes, reflection and callbacks.
class IPhysicalDamageProvider {
public:
    virtual ~IPhysicalDamageProvider() = default;
    virtual void Begin() = 0;
    [[nodiscard]] virtual CombatDamagePair Evaluate(const PhysicalInput&) = 0;
    virtual void End(bool success) noexcept = 0;
};

[[nodiscard]] std::unique_ptr<IPhysicalDamageProvider> CreatePhysicalProvider();
// One application lease, also borrowed by battles on the same game thread.
// No process-lifetime owner; releasing the last lease destroys the VM state.
[[nodiscard]] std::shared_ptr<IPhysicalDamageProvider> AcquirePhysicalProvider();
} // namespace pal4
