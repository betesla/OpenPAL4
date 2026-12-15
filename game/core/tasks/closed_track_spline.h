#pragma once

#include "core/tasks/track_point_array.h"

#include <span>
#include <vector>

namespace pal4 {

// Closed cubic B-spline interpolating the authored track points (type 2,
// smooth path). The original sampler interpolates its 1/256 basis table.
class ClosedTrackSpline final {
public:
    explicit ClosedTrackSpline(std::span<const TrackPoint> points);
    [[nodiscard]] TrackPoint Sample(float normalized_time) const;

private:
    std::vector<TrackPoint> controls_;
};

}  // namespace pal4
