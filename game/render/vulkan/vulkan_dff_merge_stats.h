#pragma once
#include <cstdint>
namespace pal4::vulkan {
struct VulkanDffMergeStats {std::uint64_t candidates{},adjacentMatches{},runs{},maxRun{};};
// Aggregate for the last profiled main-world render on this thread.
VulkanDffMergeStats LastVulkanDffMergeStats() noexcept;
}
