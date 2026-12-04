#pragma once
#include <cstdint>
namespace pal4 {
struct UiFrameTimerText {
    std::uint32_t control{};
    std::uint32_t data{};
    std::uint32_t length{};
    std::uint32_t capacity{};
};
}
