#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/physical_provider.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/base/random_number_generator.h"

#include <bit>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
// Called by an original-data fixture after constructing its SkillSystem and
// registering two distinct live actors.
void TestNormalAttackProbability(CombatActorRegistry& registry,
    const CombatFormulaCatalog& formulas, CombatSkillSystemOwner& system,
    IPhysicalDamageProvider* provider, std::uint32_t attacker, std::uint32_t target) {
    auto& random = system.Random();
    if (attacker == target) throw std::invalid_argument("distinct test actors required");
    auto read = [&](std::uint32_t actor, std::uint32_t index) {
        return registry.Kind(actor) == CombatActorKind::player
            ? registry.Player(actor).CurrentPropertyWord(index)
            : registry.Monster(actor).CurrentPropertyWord(index);
    };
    const auto saved_random = random;
    struct Restore final {
        RandomNumberGenerator& rng;
        RandomNumberGenerator saved;
        ~Restore() { rng = saved; }
    } restore{random, saved_random};
    CombatNormalAttackProbability probability(registry, formulas, system, provider);
    random.Seed(123u);
    auto expected_rng = random;
    const auto hit_roll = static_cast<float>(static_cast<double>(expected_rng.Next() % 1000u) * 0.001);
    const auto delta = std::bit_cast<std::int32_t>(read(attacker, 7u) - read(target, 7u));
    const auto scaled = static_cast<float>(static_cast<double>(formulas.FloatAt(4)) * delta);
    const auto hit_rate = std::clamp(static_cast<double>(formulas.FloatAt(22)) + scaled +
        std::bit_cast<float>(read(attacker, 9u)), 0.0, 1.0);
    if (probability.CheckHit(attacker, target) != (hit_rate > hit_roll))
        throw std::runtime_error("actual actor hit rate");
    const auto float_roll = static_cast<double>(expected_rng.Next() % 1000u) * 0.001;
    const auto threshold = static_cast<double>(std::bit_cast<float>(read(target, 10u))) +
        static_cast<double>(0.01f);
    if (probability.CheckFloatProperty(attacker, target) != (float_roll < threshold))
        throw std::runtime_error("actual target float rate");
    if (!probability.CheckDodge(attacker, target, 2.0f) ||
        probability.CheckDodge(attacker, target, -2.0f))
        throw std::runtime_error("forced dodge bounds");
    if (random.Index() != 4u) throw std::runtime_error("probability RNG draw count");
    try {
        (void)probability.CheckHit(0u, target);
        throw std::runtime_error("invalid actor was accepted");
    } catch (const std::out_of_range&) {}
    if (random.Index() != 4u) throw std::runtime_error("invalid actor consumed RNG");
    random.Seed(987u);
#ifdef PAL4_MOD_COMBAT
    CombatNormalAttackProbability absent(registry, formulas, system);
    // The detached native calculator is the reference since P2. Compare
    // the official provider against it, including the entire random stream.
    if (!provider) throw std::runtime_error("official physical rule not mounted");
    const auto baseline = absent.Calculate(attacker, target, false);
    const auto native_rng = random.Capture();
    random.Seed(987u);
#endif
    const auto impact = [&] {
#ifdef PAL4_MOD_COMBAT
        provider->Begin();
        try {
            const auto damage = probability.Calculate(attacker, target, false);
            provider->End(true);
            return damage;
        } catch (...) {
            provider->End(false);
            throw;
        }
#else
        return probability.Calculate(attacker, target, false);
#endif
    };
    const auto normal = impact();
#ifdef PAL4_MOD_COMBAT
    if (normal.main != baseline.main || normal.secondary != baseline.secondary ||
        random.Capture() != native_rng)
        throw std::runtime_error("official physical damage diverged from detached native calculation");
#endif
    if (random.Index() != 6u || !std::isfinite(normal.main) || !std::isfinite(normal.secondary))
        throw std::runtime_error("normal damage calculation or RNG count");
    random.Seed(987u);
    const auto repeat = impact();
    if (normal.main != repeat.main || normal.secondary != repeat.secondary)
        throw std::runtime_error("normal damage is not deterministic");
    random.Seed(987u);
    const auto extended = probability.CalculateExtended(attacker, target, false);
    if (random.Index() != 5u || !std::isfinite(extended.main) || !std::isfinite(extended.secondary))
        throw std::runtime_error("extended damage calculation or RNG count");
#ifdef PAL4_MOD_COMBAT
    const auto after = random.Capture();
    random.Seed(987u);
    const auto independent = absent.CalculateExtended(attacker, target, false);
    if (independent.main != extended.main || independent.secondary != extended.secondary ||
        random.Capture() != after)
        throw std::runtime_error("extended attack depends on physical provider");
#endif
}
}
