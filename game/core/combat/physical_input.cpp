#include "core/combat/physical_input.h"

#include "core/combat/combat_event_property.h"

namespace pal4 {
namespace {
PhysicalRoll CaptureRoll(ICombatNormalDamageRuntime& runtime, std::uint32_t first) {
    return {runtime.DatabaseFactor(first), runtime.DatabaseFactor(first + 1u),
            runtime.RandomNumber()};
}
}  // namespace

PhysicalInput CapturePhysicalInput(
    std::uint32_t attacker, std::uint32_t defender, bool skip_half,
    ICombatNormalDamageRuntime& runtime) {
    PhysicalInput input;
    input.attack_stat = runtime.ActorStat(attacker, 3u);
    input.scaling = runtime.DatabaseFactor(0u);
    input.defense_stat = runtime.ActorStat(defender, 4u);
    input.roll = CaptureRoll(runtime, 1u);
    input.actor_factor = runtime.ActorDamageFactor(attacker, 1u);
    const auto target_element = runtime.ReadWord(defender + 340u);
    input.target_factor = runtime.ActorTargetFactor(attacker, target_element);
    input.secondary_factor = runtime.DefenderSecondaryFactor(defender, 0u);
    input.reduction = runtime.DefenderReduction(defender, 0u);
    input.apply_half = !skip_half && runtime.ReadWord(defender + 660u) == 1u;
    if (input.apply_half)
        input.half = runtime.HalfValue(attacker, defender);
    input.bonus = runtime.ActorBonus(attacker, 0u);

    // Do not hoist repeated reads: an actor getter may be stateful.
    for (std::uint32_t i = 0; i < input.elements.size(); ++i) {
        auto& element = input.elements[i];
        element.stat = runtime.ActorStat(attacker, 7u);
        element.bonus = runtime.ActorBonus(attacker, i + 1u);
        element.scaling = runtime.DatabaseFactor(5u);
        element.attacker_element = runtime.ActorElement(attacker, i);
        element.defender_element = runtime.ActorElement(defender, CombatDamageState::Next(i));
        element.roll = CaptureRoll(runtime, 6u);
        element.actor_factor = runtime.ActorDamageFactor(attacker, 0u);
    }
    return input;
}

}  // namespace pal4
