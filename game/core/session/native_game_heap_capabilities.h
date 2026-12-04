#pragma once
#include <cstddef>
extern "C" {
int pal4_game_morecore_can_trim();
int pal4_game_trim(std::size_t padding);
}
