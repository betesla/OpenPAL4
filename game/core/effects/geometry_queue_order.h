#pragma once
#include <cstdint>
#include <span>
#include <vector>
namespace pal4::portable {
// Opaque caller IDs and original squared distances, in original enqueue order.
// The shared game sorter decides equal-key ordering; no host stable_sort policy.
struct GeometryQueueEntry { std::uint32_t id{}; float distance{}; };
void SortGeometryQueueEntries(std::span<GeometryQueueEntry> entries);
std::vector<std::uint32_t> OriginalGeometryQueueOrder(std::span<const GeometryQueueEntry> entries);
float OriginalGeometryQueueDistance(const float* point, const float* camera);
}
