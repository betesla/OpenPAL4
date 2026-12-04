#pragma once
#include <cstdint>
#include <string>

namespace pal4 {
struct NumberedGameRecord {
    std::int32_t threshold;
    std::string first_text;
    std::string second_text;
};
}
