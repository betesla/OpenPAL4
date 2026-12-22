#include "core/effects/geometry_queue_order.h"
#include "core/compat/rw_geometry_plugin.h"
#include "core/compat/geometry_sort.h"
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
void SortGeometryQueueEntries(std::span<GeometryQueueEntry> sorted) {
    if (sorted.size() > 1000000) throw std::invalid_argument("geometry queue capacity exceeded");
    for (const auto& entry : sorted)
        if (!std::isfinite(entry.distance) || entry.distance < 0) throw std::invalid_argument("invalid geometry queue distance");
    auto read = [&](std::size_t i) { return sorted[i]; };
    auto write = [&](std::size_t i, GeometryQueueEntry value) { sorted[i] = value; };
    const auto greater = [](GeometryQueueEntry a, GeometryQueueEntry b) { return a.distance > b.distance; };
    if (sorted.size() > 16) detail::GeometryQuickSort(std::size_t{0}, sorted.size(), std::size_t{1}, read, write, greater);
    detail::GeometryInsertionSort(std::size_t{0}, sorted.size(), std::size_t{1}, read, write, greater);
}
std::vector<std::uint32_t> OriginalGeometryQueueOrder(std::span<const GeometryQueueEntry> entries) {
    if (entries.size() > 1000000) throw std::invalid_argument("geometry queue capacity exceeded");
    std::vector<GeometryQueueEntry> sorted(entries.begin(), entries.end());
    SortGeometryQueueEntries(sorted);
    std::vector<std::uint32_t> output; output.reserve(sorted.size());
    for (const auto& entry : sorted) output.push_back(entry.id);
    return output;
}
float OriginalGeometryQueueDistance(const float* point,const float* camera){
    return RwGeometryPlugin::CalculateSquaredDistance({point[0],point[1],point[2]},{camera[0],camera[1],camera[2]});
}
}
