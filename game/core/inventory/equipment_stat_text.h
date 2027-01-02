#pragma once

#include <cstdint>
#include <string>

namespace pal4 {

// Original EquipmentWindow uses FormatEditbox markup, not HTML. Keep the
// leading space and colour only the signed change, never the current value.
[[nodiscard]] inline std::string FormatEquipmentStat(std::int32_t original,
                                                     std::int32_t projected) {
    const auto change = static_cast<std::int64_t>(projected) - original;
    if (change == 0) return " " + std::to_string(original);
    const auto value = "<font name=systemBold> " +
        std::to_string(original) + "</font><font name=systemBold>";
    if (change > 0)
        return value + "<colour red=20 green=84 blue=208 alpha=255>+" +
               std::to_string(change) + "</colour></font>";
    return value + "<colour red=204 green=48 blue=0 alpha=255>" +
           std::to_string(change) + "</colour></font>";
}

}  // namespace pal4
