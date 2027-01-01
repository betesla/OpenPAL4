#include "core/combat/combat_normal_damage_calculator.h"

namespace pal4 {

// Keep the original runtime reads independent of CapturePhysicalInput so
// parity tests also detect changes to sampling order and conditional reads.
CombatDamagePair* CombatNormalDamageCalculator::Calculate(
    CombatDamagePair& output, std::uint32_t attacker,
    std::uint32_t defender, bool skip_half,
    ICombatNormalDamageRuntime& runtime) {
    const auto attack_stat = static_cast<float>(
        runtime.ActorStat(attacker, 3u));
    const auto scaled_stat = static_cast<float>(
        static_cast<double>(runtime.DatabaseFactor(0u)) * attack_stat);
    const auto defense_stat = runtime.ActorStat(defender, 4u);
    auto base = static_cast<float>(
        static_cast<double>(scaled_stat) - defense_stat);
    if (base < 0.0f)
        base = 0.0f;

    const auto first = runtime.DatabaseFactor(1u);
    const auto second = runtime.DatabaseFactor(2u);
    const auto random_factor = RandomFactor(first, second, runtime);
    const auto base_product = static_cast<float>(
        static_cast<double>(random_factor) * base);
    const auto actor_product = static_cast<float>(
        runtime.ActorDamageFactor(attacker, 1u) * base_product);
    const auto target_element = runtime.ReadWord(defender + 340u);
    const auto adjusted_product = static_cast<float>(
        runtime.ActorTargetFactor(attacker, target_element) * actor_product);
    const auto secondary = static_cast<float>(
        runtime.DefenderSecondaryFactor(defender, 0u) * adjusted_product);
    auto main = static_cast<float>(
        (1.0 - runtime.DefenderReduction(defender, 0u)) * adjusted_product);
    if (!skip_half && runtime.ReadWord(defender + 660u) == 1u)
        main = static_cast<float>(
            runtime.HalfValue(attacker, defender) * main);
    main = static_cast<float>(
        static_cast<double>(runtime.ActorBonus(attacker, 0u)) + main);

    const auto elemental_total = ElementalTotal(attacker, defender, runtime);

    output.main = -(elemental_total + main);
    output.secondary = -secondary;
    return &output;
}

}  // namespace pal4
