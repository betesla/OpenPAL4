#pragma once
#include <array>
#include <string_view>

namespace pal4 {
// Native kuang0 atlas; skill icon indices are one-based.
inline constexpr std::array<std::string_view, 28> kStatusImages{{
    "ding", "feng", "jing", "mian", "luan", "kuang", "shui",
    "huo", "lei", "fen", "tu", "jin", "bi", "jie", "ying",
    "ning", "bi2", "sheng", "wu1", "fang1", "su1", "yun1",
    "ling1", "wu2", "fang2", "su2", "yun2", "ling2",
}};
}
