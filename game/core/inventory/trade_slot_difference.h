#pragma once
#include <cstdint>
#include <string>

namespace pal4 {
inline std::string TradeSlotDifferenceText(std::int32_t value) {
    if (value == 0) return {};
    if (value > 0)
        return "<font name=systemBold><colour red=20 green=84 blue=208 alpha=255>+" +
            std::to_string(value) + "</colour></font>";
    const auto magnitude = 0u - static_cast<std::uint32_t>(value);
    return "<font name=systemBold><colour red=204 green=48 blue=0 alpha=255>-" +
        std::to_string(magnitude) + "</colour></font>";
}
} // namespace pal4
