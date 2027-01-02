#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace pal4::portable {
// One synchronous music owner. Never stores mixer handles or transport state.
// Inputs are original leaf MP3 names (e.g. p01-1.mp3), not filesystem paths.
class MusicLibrary final {
public:
    MusicLibrary();
    ~MusicLibrary();
    std::vector<std::uint8_t> Read(const std::filesystem::path& game_data,std::string_view member);
    // The RW host still uses its original native archive owner for loose SMPs.
    // Only absence permits fallback: damaged archives must report an error.
    std::optional<std::vector<std::uint8_t>> ReadPacked(
        const std::filesystem::path& game_data,std::string_view member);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
