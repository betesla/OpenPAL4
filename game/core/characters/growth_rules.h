#pragma once

#include "core/mods/rule.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

// Called only while creating a role or committing a level change. Script and
// battle code share the same values without exposing player memory or a VM.
namespace pal4::growth_rules {
inline constexpr std::string_view api = "pal4.rules.growth";

inline std::int32_t Integer(std::string_view method,
                           std::initializer_list<mods::rules::Input> fields,
                           std::int32_t original, std::int32_t low, std::int32_t high) noexcept {
    if (low > high || !mods::rules::bound(api)) return original;
    double value = original;
    if (!mods::rules::decide(api, method, fields, {{"value",value,double(low),double(high),true}}) ||
        !std::isfinite(value) || std::trunc(value) != value || value < low || value > high)
        return original;
    return static_cast<std::int32_t>(value);
}

inline std::int32_t Upper(std::uint32_t role, std::int32_t level,
                          std::uint32_t threshold, std::int32_t lower = 0) noexcept {
    const auto upper = std::bit_cast<std::int32_t>(threshold - 1u);
    if (threshold == 0 || threshold > 2147483647u) return upper;
    return Integer("growthUpper", {{"role",role},{"level",level},{"threshold",threshold}},
                   upper, std::max(lower, 0), upper);
}

inline std::int32_t Carry(std::uint32_t role, std::int32_t level,
                          std::int32_t experience, std::int32_t lower,
                          std::int32_t upper) noexcept {
    const auto original = std::min(std::max(experience, lower), upper);
    return Integer("growthCarry", {{"role",role},{"level",level},{"experience",experience},
                   {"lower",lower},{"upper",upper}}, original, lower, upper);
}

inline std::int32_t Restore(std::uint32_t role, std::int32_t level,
                            std::uint32_t slot, std::int32_t maximum) noexcept {
    return Integer("growthRestore", {{"role",role},{"level",level},{"slot",slot},
                   {"maximum",maximum}}, maximum, 0, maximum);
}

inline bool Learn(std::uint32_t role, std::int32_t level,
                  std::uint32_t stunt, std::int32_t required) noexcept {
    if (required <= 0) return false; // not learnable by this role
    return Integer("growthLearn", {{"role",role},{"level",level},{"stunt",stunt},
                   {"required",required}}, required <= level ? 1 : 0, 0, 1) != 0;
}

inline void Stats(std::uint32_t role, std::int32_t level,
                  std::array<std::uint32_t,8>& words) noexcept {
    if (!mods::rules::bound(api)) return;
    std::array<double,8> v{};
    for (std::size_t i=0; i<v.size(); ++i) v[i] = std::bit_cast<std::int32_t>(words[i]);
    if (!mods::rules::decide(api, "growthStats",
            {{"role",role},{"level",level},{"hp",v[0]},{"rage",v[1]},
             {"mp",v[2]},{"attack",v[3]},{"defense",v[4]},{"speed",v[5]},
             {"luck",v[6]},{"spirit",v[7]}},
            {{"hp",v[0],1,2147483647,true},{"rage",v[1],0,2147483647,true},
             {"mp",v[2],0,2147483647,true},{"attack",v[3],0,2147483647,true},
             {"defense",v[4],0,2147483647,true},{"speed",v[5],0,2147483647,true},
             {"luck",v[6],0,2147483647,true},{"spirit",v[7],0,2147483647,true}})) return;
    for (std::size_t i=0; i<v.size(); ++i) {
        if (!std::isfinite(v[i]) || v[i] != std::trunc(v[i]) ||
            v[i] < (i == 0 ? 1 : 0) || v[i] > 2147483647) return;
    }
    for (std::size_t i=0; i<v.size(); ++i) words[i] = static_cast<std::uint32_t>(v[i]);
}
} // namespace pal4::growth_rules
