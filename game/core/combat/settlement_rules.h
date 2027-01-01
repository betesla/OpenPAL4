#pragma once

#include "core/mods/rule.h"
#include <array>
#include <cmath>

namespace pal4::settlement {
inline constexpr std::string_view api = "pal4.rules.settlement";

inline double Choose(std::string_view method,
                     std::initializer_list<mods::rules::Input> input,
                     double original, double low = 0, double high = 4294967295.0,
                     bool integer = true) noexcept {
    if (!mods::rules::bound(api) || !std::isfinite(original)) return original;
    for (const auto& field : input)
        if (!std::isfinite(field.value)) return original;
    double value = original;
    if (!mods::rules::decide(api, method, input, {{"value",value,low,high,integer}}) ||
        !std::isfinite(value) || value < low || value > high ||
        (integer && std::trunc(value) != value)) return original;
    return value;
}

struct Plan {
    std::array<std::uint32_t,6> types{};
    std::uint32_t count{};
    double multiplier{1};
};

inline Plan RankPlan(std::uint32_t rank, Plan original) noexcept {
    if (!mods::rules::bound(api)) return original;
    double n = original.count, m = original.multiplier;
    double t[6]{};
    for (unsigned i=0; i<6; ++i) t[i] = original.types[i];
    if (!mods::rules::decide(api,"settleRank",{{"rank",rank}},
            {{"count",n,0,6,true},{"t0",t[0],0,6,true},{"t1",t[1],0,6,true},
             {"t2",t[2],0,6,true},{"t3",t[3],0,6,true},{"t4",t[4],0,6,true},
             {"t5",t[5],0,6,true},{"multiplier",m,0,32}})) return original;
    if (!std::isfinite(n) || n<0 || n>6 || n!=std::trunc(n) ||
        !std::isfinite(m) || m<0 || m>32) return original;
    Plan result;
    result.count = static_cast<std::uint32_t>(n);
    result.multiplier = m;
    for (unsigned i=0; i<6; ++i) {
        if (!std::isfinite(t[i]) || t[i]!=std::trunc(t[i]) ||
            (i<n ? t[i]<1 || t[i]>6 : t[i]!=0)) return original;
        result.types[i] = static_cast<std::uint32_t>(t[i]);
    }
    return result;
}
}  // namespace pal4::settlement
