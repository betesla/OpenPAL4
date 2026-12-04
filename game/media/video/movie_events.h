#pragma once
#include <cstdint>
#include <string>
namespace pal4::sdl_game {
enum class MovieEventKind { requested, started, completed, skipped, failed, cancelled };
struct MovieEvent {
    std::uint64_t sequence{}, generation{}, operation{};
    MovieEventKind kind{};
    std::string member, detail;
};
}
