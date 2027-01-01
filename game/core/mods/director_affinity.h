#pragma once
#include <nlohmann/json.hpp>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace pal4::mods::director {
// Same live value channels as CombatSkillDamageProvider. Only the values cross
// the service boundary; no native property indices, pointers or setters.
template<class Actor> nlohmann::json affinity(const Actor& actor) {
    const auto integer = [&](unsigned i) {
        return std::bit_cast<std::int32_t>(actor.CurrentPropertyWord(i));
    };
    const auto scalar = [&](unsigned i) {
        const float x=std::bit_cast<float>(actor.CurrentPropertyWord(i));
        if(!std::isfinite(x))throw std::invalid_argument("invalid combat channel");
        return x;
    };
    std::array<std::int32_t,5> elements;
    std::array<std::int32_t,6> bonus;
    std::array<float,6> react,extract;
    for(unsigned i=0;i<elements.size();++i)elements[i]=integer(31+i);
    for(unsigned i=0;i<bonus.size();++i){
        bonus[i]=integer(13+i);
        react[i]=scalar(19+i);
        extract[i]=scalar(25+i);
    }
    return {{"elements",elements},{"additional",bonus},{"react",react},
            {"extract",extract},{"damage",{scalar(61),scalar(62)}}};
}
} // namespace pal4::mods::director
