#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <span>
#include <string_view>

namespace pal4::sdl_game {
// Owns the original movie stream and libmpv software decoder. No chapter,
// script waits, audio mixer or graphics API is owned here.
class SoftwareMoviePlayer final {
public:
    struct Status { bool loaded{}, ended{}; int error{}; unsigned frames{}; double position{}; };
    using FrameSink = std::function<void(std::span<const std::uint8_t>, int, int)>;

    SoftwareMoviePlayer(const std::filesystem::path& gameData, std::string_view member,
                        std::string_view audioBackend, std::ostream& trace);
    ~SoftwareMoviePlayer();
    void Poll();
    void Pause(bool);
    bool DrawRgba(int width, int height, const FrameSink&);
    Status State() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
