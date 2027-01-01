#pragma once
#include <algorithm>
#include <cstdint>

namespace pal4::mods {
// Read once when creating a combat actor. No link-time dependency on the
// signed content runtime in the ordinary player, tools or combat unit tests.
struct PartyBoost {
    std::int32_t attack{},defense{},speed{};
    std::int32_t project(std::uint32_t index,std::int32_t value) const noexcept {
        const auto extra=index==3?attack:index==4?defense:index==5?speed:0;
        if(!extra)return value;
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(
            std::int64_t(value)+extra,index==5?1:0,1000000));
    }
};
inline thread_local PartyBoost (*partyEquipment)(std::uint32_t){};
} // namespace pal4::mods
