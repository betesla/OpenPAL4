#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace pal4 {

class GameDataBitsetCodec final {
public:
    // IDA 0x5c3c60: word zero contains bits 0..31; text begins at bit 127.
    [[nodiscard]] static std::string& ToString(
        const std::array<std::uint32_t, 4>& words,
        std::string& destination);
    // IDA 5C39A0..5C3A12: parse the first min(length,128) characters in
    // reverse order. In particular, an overlong string does not use its tail.
    [[nodiscard]] static std::array<std::uint32_t, 4> FromString(std::string_view text);
    // IDA 0x5c3e90 and 0x5c4280, respectively.
    [[nodiscard]] static std::array<std::uint32_t, 4>& SetBit(
        std::array<std::uint32_t, 4>& words,
        std::uint32_t position, bool value);
    [[nodiscard]] static std::uint32_t& SetBit32(
        std::uint32_t& word, std::uint32_t position, bool value);
};

}  // namespace pal4
