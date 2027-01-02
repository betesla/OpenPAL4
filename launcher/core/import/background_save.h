#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace pal4::launcher {
// Match Android BackgroundSave. Never allocate from a length in an archive.
// Full validation still belongs to the game loader.
inline bool HasBackgroundSave(const std::filesystem::path& root) {
    std::ifstream file(root / ".resume/save/0.dat", std::ios::binary);
    auto read32 = [&] {
        unsigned char b[4]{};
        file.read(reinterpret_cast<char*>(b), 4);
        return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) |
            (std::uint32_t(b[2]) << 16) | (std::uint32_t(b[3]) << 24);
    };
    const auto length = read32();
    if (!file || !file.seekg(4LL + length + 52)) return false;
    constexpr std::string_view marker = "GA_SERIALIZE_FLAG";
    if (read32() != marker.size()) return false;
    char bytes[marker.size()];
    return file.read(bytes, sizeof bytes) && std::string_view(bytes, sizeof bytes) == marker;
}
} // namespace pal4::launcher
