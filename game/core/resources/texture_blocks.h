#pragma once
#include <cstdint>
#include <vector>
namespace pal4::portable {
enum class BlockCompression : unsigned {bc1=1,bc2=3,bc3=5};
// Original DDS block rows, top down, one vector per declared mip level.
// Dimensions derive from Texture; no driver enum or native handle is stored.
struct TextureBlocks {
    BlockCompression compression{};
    std::vector<std::vector<std::uint8_t>> levels;
};
}
