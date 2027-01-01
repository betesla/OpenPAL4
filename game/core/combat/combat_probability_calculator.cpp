#include "core/combat/combat_probability_calculator.h"

#include "core/mods/rule.h"

#include <bit>
#include <cmath>
#include <limits>
#include <string_view>

namespace pal4 {
namespace {

// Do not expose a live roll or an actor address. Resolve a threshold once
// from the caller's original reads. No provider can force an extra draw.
constexpr std::string_view kProbabilityApi="pal4.rules.probability";
double ResolveThreshold(const char* method, std::initializer_list<mods::rules::Input> fields,
                        double native, double low=-std::numeric_limits<double>::max(),
                        double high=std::numeric_limits<double>::max()) {
    if(!std::isfinite(native) || !mods::rules::bound(kProbabilityApi))return native;
    for(const auto& f:fields)if(!std::isfinite(f.value))return native;
    double value=native;
    if(!mods::rules::decide(kProbabilityApi,method,fields,{{"value",value,low,high}}) ||
       !std::isfinite(value) || value<low || value>high)return native;
    return value;
}

float DatabaseFactor(std::uint32_t index,
                     ICombatProbabilityRuntime& runtime) {
    return runtime.DatabaseFactor(index);
}

std::int32_t SignedDifference(std::uint32_t left, std::uint32_t right) {
    return std::bit_cast<std::int32_t>(left - right);
}

double ClampUnit(double value) {
    if (value > 1.0)
        return 1.0;
    if (value < 0.0)
        return 0.0;
    return value;
}

float Roll(ICombatProbabilityRuntime& runtime) {
    return static_cast<float>(
        static_cast<double>(runtime.RandomNumber() % 1000u) * 0.001);
}

bool CheckIndexedThreshold(std::uint32_t context, std::uint32_t index,
                           std::uint32_t last_index,
                           std::uint32_t first_offset,
                           ICombatProbabilityRuntime& runtime) {
    const auto threshold = index <= last_index ?
        std::bit_cast<float>(runtime.ReadWord(
            context + first_offset + index * 4u)) :
        static_cast<float>(std::bit_cast<std::int32_t>(index));
    const auto roll = static_cast<double>(runtime.RandomNumber() % 1000u) *
                      0.001;
    const auto group=last_index==5u?1u:last_index==6u?2u:3u;
    return roll < ResolveThreshold("probIndexed",{{"group",group},{"index",index},
        {"threshold",threshold}},threshold);
}

}  // namespace

float ICombatProbabilityRuntime::DatabaseFactor(std::uint32_t index) {
    return FloatArrayElement(GameDatabase() + 184u, index);
}

double CombatProbabilityCalculator::HitRate(
    std::uint32_t attacker, std::uint32_t defender,
    ICombatProbabilityRuntime& runtime) {
    const auto defender_stat = runtime.ReadWord(defender + 28u);
    const auto attacker_stat = runtime.ReadWord(attacker + 28u);
    const auto delta = SignedDifference(attacker_stat, defender_stat);
    const auto scale = DatabaseFactor(4u, runtime);
    const auto scaled_delta = static_cast<float>(
        static_cast<double>(scale) * delta);
    const auto base = DatabaseFactor(22u, runtime);
    const auto bonus = std::bit_cast<float>(
        runtime.ReadWord(attacker + 36u));
    return ResolveThreshold("probHit",{{"attack",attacker_stat},{"defense",defender_stat},
        {"scale",scale},{"base",base},{"bonus",bonus}},
        ClampUnit(static_cast<double>(base)+scaled_delta+bonus),0.,1.);
}

bool CombatProbabilityCalculator::CheckHit(
    std::uint32_t attacker, std::uint32_t defender,
    ICombatProbabilityRuntime& runtime) {
    const auto roll = Roll(runtime);
    return HitRate(attacker, defender, runtime) > roll;
}

double CombatProbabilityCalculator::DodgeRate(
    std::uint32_t attacker, std::uint32_t defender,
    ICombatProbabilityRuntime& runtime) {
    const auto defender_first = runtime.ReadWord(defender + 220u);
    const auto attacker_first = runtime.ReadWord(attacker + 220u);
    const auto first_scale = DatabaseFactor(20u, runtime);
    const auto defender_second = runtime.ReadWord(defender + 24u);
    const auto attacker_second = runtime.ReadWord(attacker + 24u);
    const auto first_delta = SignedDifference(attacker_first, defender_first);
    const auto first_term = static_cast<float>(
        static_cast<double>(first_scale) * first_delta);
    const auto second_scale = DatabaseFactor(21u, runtime);
    const auto second_delta = SignedDifference(attacker_second, defender_second);
    const auto second_term = static_cast<float>(
        static_cast<double>(second_scale) * second_delta);
    const auto base = DatabaseFactor(19u, runtime);
    const auto bonus = std::bit_cast<float>(
        runtime.ReadWord(attacker + 44u));
    return ResolveThreshold("probDodge",{{"attackFirst",attacker_first},{"defenseFirst",defender_first},
        {"attackSecond",attacker_second},{"defenseSecond",defender_second},
        {"firstScale",first_scale},{"secondScale",second_scale},{"base",base},{"bonus",bonus}},
        ClampUnit(static_cast<double>(base)+first_term+second_term+bonus),0.,1.);
}

bool CombatProbabilityCalculator::CheckDodge(
    std::uint32_t attacker, std::uint32_t defender,
    float extra, ICombatProbabilityRuntime& runtime) {
    const auto roll = Roll(runtime);
    return DodgeRate(attacker, defender, runtime) + extra > roll;
}

double CombatProbabilityCalculator::CriticalRate(
    float numerator, float denominator,
    ICombatProbabilityRuntime& runtime) {
    const auto scale = DatabaseFactor(9u, runtime);
    const auto rate = static_cast<double>(scale) *
                      (static_cast<double>(numerator) / denominator);
    const auto capped=rate > 1.0 ? 1.0 : rate;
    // A signed zero denominator cannot round-trip through JS JSON.
    if(denominator==0.f || !std::isfinite(rate))return capped;
    return ResolveThreshold("probCritical",{{"numerator",numerator},{"denominator",denominator},
        {"scale",scale}},capped,-std::numeric_limits<double>::max(),1.);
}

bool CombatProbabilityCalculator::CheckCritical(
    float numerator, float denominator,
    ICombatProbabilityRuntime& runtime) {
    const auto roll = Roll(runtime);
    return CriticalRate(numerator, denominator, runtime) > roll;
}

double CombatProbabilityCalculator::FloatPropertyThreshold(
    [[maybe_unused]] std::uint32_t source, std::uint32_t target,
    ICombatProbabilityRuntime& runtime) {
    const auto property = std::bit_cast<float>(runtime.ReadWord(target + 40u));
    return ResolveThreshold("probFloat",{{"property",property}},
        static_cast<double>(property)+static_cast<double>(0.01f));
}

bool CombatProbabilityCalculator::CheckFloatProperty(
    std::uint32_t source, std::uint32_t target,
    ICombatProbabilityRuntime& runtime) {
    const auto roll = static_cast<double>(runtime.RandomNumber() % 1000u) *
                      0.001;
    return roll < FloatPropertyThreshold(source, target, runtime);
}

double CombatProbabilityCalculator::CriticalDamageMultiplier(
    std::uint32_t attacker, ICombatProbabilityRuntime& runtime) {
    const auto base = DatabaseFactor(10u, runtime);
    const auto stat = static_cast<float>(runtime.ActorStat(attacker, 5u));
    const auto scale = DatabaseFactor(11u, runtime);
    const auto raw = static_cast<double>(base) -
                     static_cast<double>(scale) * stat;
    return ResolveThreshold("probMultiplier",{{"base",base},{"stat",stat},{"scale",scale}},
        raw < 0.0 ? static_cast<double>(0.01f) : raw,0.);
}

bool CombatProbabilityCalculator::CheckPrimaryRandomCondition(
    std::uint32_t context, std::uint32_t index,
    ICombatProbabilityRuntime& runtime) {
    return CheckIndexedThreshold(context, index, 5u, 144u, runtime);
}

bool CombatProbabilityCalculator::CheckSecondaryRandomCondition(
    std::uint32_t context, std::uint32_t index,
    ICombatProbabilityRuntime& runtime) {
    return CheckIndexedThreshold(context, index, 6u, 168u, runtime);
}

bool CombatProbabilityCalculator::CheckTertiaryRandomCondition(
    std::uint32_t context, std::uint32_t index,
    ICombatProbabilityRuntime& runtime) {
    return CheckIndexedThreshold(context, index, 1u, 196u, runtime);
}

}  // namespace pal4
