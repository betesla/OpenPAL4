#pragma once

#include <array>
#include <optional>
#include <string>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace pal4::switch_game {
inline std::optional<std::string> EditFeedbackText(int field, const std::string& initial) {
    if (field < 1 || field > 3) return {};
    constexpr unsigned commentLimit = 400;
    SwkbdConfig keyboard{};
    if (R_FAILED(swkbdCreate(&keyboard, 0))) return {};
    swkbdConfigMakePresetDefault(&keyboard);
    // The default preset restricts input to QWERTY. Allow the system language
    // picker and IME candidates, including simplified and traditional Chinese.
    swkbdConfigSetType(&keyboard, SwkbdType_All);
    swkbdConfigSetDicFlag(&keyboard, 1);
    swkbdConfigSetReturnButtonFlag(&keyboard, field != 1);
    swkbdConfigSetStringLenMax(&keyboard, field == 1 ? 64 : field == 3 ? 256 : commentLimit);
    swkbdConfigSetGuideText(&keyboard, field == 1 ? "输入昵称" : field == 3 ? "输入标记说明" : "输入反馈内容");
    swkbdConfigSetInitialText(&keyboard, initial.c_str());
    std::array<char, 4 * commentLimit + 1> buffer{};
    const auto result = swkbdShow(&keyboard, buffer.data(), buffer.size());
    swkbdClose(&keyboard);
    if (R_FAILED(result)) return {};
    return std::string(buffer.data());
}
} // namespace pal4::switch_game
