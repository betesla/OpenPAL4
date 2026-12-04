#pragma once

#include <array>
#include <string_view>

namespace pal4 {

inline constexpr std::array<std::string_view, 21> kOriginalWorldMapLocations{
    "M05", "Q05", "M15", "M03", "Q13", "M17", "M13",
    "Q09", "Q08", "Q01", "Q06", "M14", "Q03", "Q02",
    "M09", "Q07", "M11", "M02", "Q04", "M19", "Q10"};

inline std::string_view WorldMapDirectionSequence(float x, float y) noexcept {
    if (x < 0.f) return y < 0.f ? "flya" : "flyc";
    return y < 0.f ? "flyb" : "flyd";
}

// Original PC24 rounds movement before either accumulation.
inline float WorldMapFlightStep(float velocity, float speed) noexcept {
    return velocity * speed;
}

} // namespace pal4
