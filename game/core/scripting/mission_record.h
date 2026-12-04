#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace pal4 {
struct MissionRecord {
    std::uint32_t id{};
    std::int32_t availability{};
    std::string title;
};
using MissionRecordSlots = std::vector<std::optional<MissionRecord>>;
}
