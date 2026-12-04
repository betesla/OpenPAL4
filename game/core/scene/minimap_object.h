#pragma once
#include <array>
#include <cstdint>
#include <string>
namespace pal4::portable {
struct MinimapObject {
    std::string name;
    std::array<float,3> position{};
    std::uint32_t marker{},visible{},uses{};
    std::uint32_t research{},hidden{};
};
}
