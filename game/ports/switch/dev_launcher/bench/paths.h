#pragma once
#include <string_view>

namespace pal4::switch_game::bench {
inline constexpr char root[] = "sdmc:/switch/pal4-bench";
inline constexpr char hub[] = "sdmc:/switch/pal4-bench/pal4-bench.nro";
inline constexpr char player[] = "sdmc:/switch/pal4-bench/bin/player.nro";
inline constexpr char baseline[] = "sdmc:/switch/pal4-bench/bin/baseline.nro";
inline bool ValidName(std::string_view name) {
    return !name.empty() && name.size() <= 32 && name != "request" && name != "status" && name != "plan" &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == name.npos;
}
} // namespace pal4::switch_game::bench
