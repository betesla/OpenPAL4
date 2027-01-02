#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace pal4 {
// Percent of each scene dimension. The output window and UI stay native.
inline constexpr std::array<std::uint32_t,5> RenderScaleLevels{50,67,75,85,100};
inline constexpr std::uint32_t NormalizeRenderScalePercent(std::uint32_t value) noexcept {
    return std::find(RenderScaleLevels.begin(),RenderScaleLevels.end(),value)!=RenderScaleLevels.end()
        ? value : 100u;
}
inline std::optional<std::uint32_t> ParseRenderScalePercent(std::string_view text) noexcept {
    if(text.empty() || text.front()=='0')return std::nullopt;
    std::uint32_t value{};
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=end || NormalizeRenderScalePercent(value)!=value)
        return std::nullopt;
    return value;
}
} // namespace pal4
