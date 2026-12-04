#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace pal4::portable {
std::vector<std::uint8_t> EncodeSaveThumbnail(std::span<const std::uint8_t> sceneRgba);
}
