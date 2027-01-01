#include "core/mods/combat_policy.h"
#include "core/combat/combat_normal_damage_calculator.h"

#include "core/combat/combat_event_property.h"
#include "core/mods/rule.h"

#include <cstdint>
#include <utility>

namespace pal4 {
namespace {

constexpr std::string_view kDamageService="pal4.rules.damage";

// Providers see immutable, already sampled inputs. They cannot advance the
// game's RNG, retain an actor pointer or commit half of a damage pair.
void DecideDamage(const char* method,std::initializer_list<mods::rules::Input> input,
                  CombatDamagePair& pair) {
    double main=pair.main, secondary=pair.secondary;
    if(mods::rules::decide(kDamageService,method,input,{{"main",main},{"secondary",secondary}})){
        pair.main=static_cast<float>(main);
        pair.secondary=static_cast<float>(secondary);
    }
}

float DatabaseFactor(std::uint32_t index,
                     ICombatNormalDamageRuntime& runtime) {
    return runtime.DatabaseFactor(index);
}

double RandomInterpolation(float first, float second,
                           ICombatNormalDamageRuntime& runtime) {
    if (first > second)
        std::swap(first, second);
    const auto sample = runtime.RandomNumber() % 1000u;
    return static_cast<double>(sample) * 0.001 *
           (static_cast<double>(second) - first) + first;
}

}  // namespace

float CombatNormalDamageCalculator::RandomFactor(
    float first, float second, ICombatNormalDamageRuntime& runtime) {
    return static_cast<float>(RandomInterpolation(first, second, runtime));
}

float CombatNormalDamageCalculator::ElementalTotal(
    std::uint32_t attacker, std::uint32_t defender,
    ICombatNormalDamageRuntime& runtime) {
    float total = 0.0f;
    for (std::uint32_t index = 0u; index < 5u; ++index) {
        const auto stat = static_cast<float>(
            runtime.ActorStat(attacker, 7u));
        const auto bonus = static_cast<float>(
            static_cast<double>(runtime.ActorBonus(attacker, index + 1u)) *
            static_cast<double>(0.01f));
        const auto database_element = DatabaseFactor(5u, runtime);
        const auto attacker_element = static_cast<float>(
            runtime.ActorElement(attacker, index));
        const auto defender_element = static_cast<float>(
            runtime.ActorElement(defender, CombatDamageState::Next(index)));
        const auto lower = DatabaseFactor(6u, runtime);
        const auto upper = DatabaseFactor(7u, runtime);
        const auto element_random = RandomFactor(lower, upper, runtime);
        const auto actor_factor = runtime.ActorDamageFactor(attacker, 0u);
        const auto element_bonus =
            (static_cast<double>(defender_element) + attacker_element) *
                static_cast<double>(0.01f) + 1.0;
        const auto contribution = actor_factor *
            (element_bonus *
             (static_cast<double>(database_element) * bonus * stat) *
             element_random);
        double next=static_cast<float>(total + contribution);
        mods::rules::decide(kDamageService,"elementStep",
            {{"index",index},{"total",total},{"stat",stat},{"bonus",bonus},
             {"factor",database_element},{"attack",attacker_element},{"defense",defender_element},
             {"roll",element_random},{"actor",actor_factor}},{{"total",next}});
        total=static_cast<float>(next);
    }
    return total;
}

float ICombatNormalDamageRuntime::DatabaseFactor(std::uint32_t index) {
    return FloatArrayElement(GameDatabase() + 184u,index);
}

CombatDamagePair* CombatNormalDamageCalculator::CalculateExtended(
    CombatDamagePair& output, std::uint32_t attacker,
    std::uint32_t defender, bool skip_half,
    ICombatNormalDamageRuntime& runtime) {
    const auto scaling = DatabaseFactor(0u, runtime);
    const auto attack_stat = runtime.ActorStat(attacker, 3u);
    const auto scaled_stat = static_cast<float>(
        static_cast<double>(attack_stat) * scaling);
    const auto defense_stat = runtime.ActorStat(defender, 4u);
    auto base = static_cast<float>(
        static_cast<double>(scaled_stat) - defense_stat);
    if (base < 0.0f)
        base = 0.0f;

    const auto multiplier=DatabaseFactor(3u,runtime);
    const auto database_product = static_cast<float>(static_cast<double>(multiplier) * base);
    const auto actor=runtime.ActorDamageFactor(attacker,1u);
    const auto actor_product = static_cast<float>(actor * database_product);
    const auto target_element = runtime.ReadWord(defender + 340u);
    const auto target=runtime.ActorTargetFactor(attacker,target_element);
    const auto adjusted_product = static_cast<float>(target * actor_product);
    const auto second=runtime.DefenderSecondaryFactor(defender,0u);
    const auto secondary=static_cast<float>(second*adjusted_product);
    const auto reduction=runtime.DefenderReduction(defender,0u);
    auto main=static_cast<float>((1.0-reduction)*adjusted_product);
    const auto half=!skip_half && runtime.ReadWord(defender+660u)==1u ?
        runtime.HalfValue(attacker,defender) : 1.0;
    main=static_cast<float>(half*main);
    const auto bonus=runtime.ActorBonus(attacker,0u);
    main=static_cast<float>(static_cast<double>(bonus)+main);

    const auto elemental_total = ElementalTotal(attacker, defender, runtime);
    output.main = -(elemental_total + main);
    output.secondary = -secondary;
    DecideDamage("extendedDamage",{{"attack",attack_stat},{"scaling",scaling},{"defense",defense_stat},
        {"multiplier",multiplier},{"actor",actor},{"target",target},{"second",second},
        {"reduction",reduction},{"half",half},{"bonus",bonus},{"elements",elemental_total}},output);
    return &output;
}

CombatDamagePair* CombatNormalDamageCalculator::CalculateSkill(
    CombatDamagePair& output, std::uint32_t attacker,
    std::uint32_t defender, std::uint32_t element_bits,
    float skill_multiplier, ICombatNormalDamageRuntime& runtime) {
    const auto stat = runtime.ActorStat(attacker, 7u);
    const auto scaled_stat = static_cast<float>(
        static_cast<double>(stat) * skill_multiplier);
    const auto factor=DatabaseFactor(5u,runtime);
    const auto database_product=static_cast<float>(static_cast<double>(factor)*scaled_stat);
    const auto attacker_element = static_cast<float>(
        runtime.ActorElement(attacker, element_bits));
    const auto defender_element = runtime.ActorElement(
        defender, CombatDamageState::Next(element_bits));
    const auto element_product = static_cast<float>(
        ((static_cast<double>(defender_element) + attacker_element) *
              static_cast<double>(0.01f) + 1.0) * database_product);
    const auto lower = DatabaseFactor(6u, runtime);
    const auto upper = DatabaseFactor(7u, runtime);
    const auto roll=RandomInterpolation(lower,upper,runtime);
    auto random_product = static_cast<float>(roll*element_product);
    if (random_product < 0.0f)
        random_product = 0.0f;
    const auto actor=runtime.ActorDamageFactor(attacker,0u);
    const auto actor_product=static_cast<float>(actor*random_product);
    const auto target_slot = element_bits + 1u;
    const auto resistance=runtime.DefenderReduction(defender,target_slot);
    const auto reduction = static_cast<float>(1.0-resistance);
    const auto second=runtime.DefenderSecondaryFactor(defender,target_slot);
    const auto secondary=static_cast<float>(second*actor_product);
    auto main = static_cast<float>(
        static_cast<double>(reduction) * actor_product);
    const auto half=runtime.ReadWord(defender+660u)==1u ? runtime.HalfValue(attacker,defender) : 1.0;
    main=static_cast<float>(half*main);
    output.main = -main;
    output.secondary = -secondary;
    DecideDamage("skillDamage",{{"stat",stat},{"multiplier",skill_multiplier},{"factor",factor},
        {"attack",attacker_element},{"defense",defender_element},{"element",element_bits},{"roll",roll},
        {"actor",actor},{"reduction",resistance},{"second",second},{"half",half}},output);
    return &output;
}

CombatDamagePair* CombatNormalDamageCalculator::CalculateMagic(
    CombatDamagePair& output, std::uint32_t attacker,
    std::uint32_t defender, float magic_multiplier,
    ICombatNormalDamageRuntime& runtime) {
    const auto attack_stat = static_cast<float>(
        runtime.ActorStat(attacker, 3u));
    const auto scaling=DatabaseFactor(0u,runtime);
    const auto scaled_stat=static_cast<float>(static_cast<double>(scaling)*attack_stat);
    const auto defense_stat = runtime.ActorStat(defender, 4u);
    auto base = static_cast<float>(
        static_cast<double>(scaled_stat) - defense_stat);
    if (base < 0.0f)
        base = 0.0f;

    const auto magic_product = static_cast<float>(
        static_cast<double>(base) * magic_multiplier);
    const auto actor=runtime.ActorDamageFactor(attacker,1u);
    const auto actor_product=static_cast<float>(actor*magic_product);
    const auto target_element = runtime.ReadWord(defender + 340u);
    const auto target=runtime.ActorTargetFactor(attacker,target_element);
    const auto adjusted_product=static_cast<float>(target*actor_product);
    const auto second=runtime.DefenderSecondaryFactor(defender,0u);
    const auto secondary=static_cast<float>(second*adjusted_product);
    const auto reduction=runtime.DefenderReduction(defender,0u);
    auto main=static_cast<float>((1.0-reduction)*adjusted_product);
    const auto half=runtime.ReadWord(defender+660u)==1u ? runtime.HalfValue(attacker,defender) : 1.0;
    main=static_cast<float>(half*main);
    const auto defender_bonus = runtime.ActorBonus(mods::combatPolicy::current().casterMagicBonus ? attacker : defender, 0u);
    output.main = -static_cast<float>(
        static_cast<double>(defender_bonus) + main);
    output.secondary = -secondary;
    DecideDamage("magicDamage",{{"attack",attack_stat},{"scaling",scaling},{"defense",defense_stat},
        {"multiplier",magic_multiplier},{"actor",actor},{"target",target},{"second",second},
        {"reduction",reduction},{"half",half},{"bonus",defender_bonus}},output);
    return &output;
}

double CombatDamageConstants::HalfValue() {
    return 0.5;
}

}  // namespace pal4
