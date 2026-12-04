#include "core/scripting/script_player_favor.h"

#include <bit>

namespace pal4 {

std::uint32_t ScriptPlayerFavor::AdjustValue(
    const std::uint32_t current, const std::int32_t delta) noexcept {
    const auto sum = current + static_cast<std::uint32_t>(delta);
    return std::bit_cast<std::int32_t>(sum) < 0 ? 0u : sum;
}

std::uint32_t ScriptPlayerFavor::Add(
    const std::int32_t first_index, const std::int32_t second_index,
    const std::int32_t delta, IScriptPlayerFavorRuntime& runtime) {
    const auto first = runtime.PlayerByIndex(
        runtime.PlayerManager(), first_index);
    if (first == 0u) return 0u;
    const auto second = runtime.PlayerByIndex(
        runtime.PlayerManager(), second_index);
    if (second == 0u) return 0u;

    const auto role = runtime.ReadWord(second + 0xa48u);
    if (role < 4u) {
        const auto address = first + 0xa38u + role * 4u;
        runtime.WriteWord(address, AdjustValue(runtime.ReadWord(address), delta));
    }
    return role;
}

}  // namespace pal4
