#pragma once
#include <array>
#include <string_view>

namespace pal4::test {
// Shortest move paths, without direct grid selection. N cycles one piece,
// A picks up or drops. Each L/R/U/D must spend exactly one step.
struct JigsawWalk { std::string_view buttons; int moves; };
inline constexpr std::array<JigsawWalk,12> kJigsawWalks{{
    {"ARANNNARANAL", 3},
    {"NNAUANALANNNAL", 3},
    {"NNALAAUANNAU", 3},
    {"NNAUANNNALANAD", 3},
    {"NNAUANNNNNNNARANNNNNADANNNNNNNAR", 4},
    {"NALANNNNAUANNNNNNNNARANNAL", 4},
    {"NNAUANNAUANALANNNNNNNAD", 4},
    {"NADANNNNNNNNNNARANNNNNNNNNAUANAL", 4},
    {"NARANNNNNNNNNNNNNARANNNNNNNNAUANNNNNNNNNNNNNAR", 4},
    {"NNNNNADAALANNNNNAL", 3},
    {"NADANALANNNNNNNAUANAL", 4},
    {"NNNNNNNAUAALANNNNNNNADANNNNNNNNNAUANNNNNNNNNNNNAR", 5},
}};
} // namespace pal4::test
