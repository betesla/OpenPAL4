#pragma once

#include "core/tasks/track_point_array.h"

#include <span>
#include <vector>

namespace pal4 {

// Closed cubic B-spline (type 2, smooth path). The reference sampler uses
// at most ten knots per control point and interpolates a 1/256 basis table.
class ClosedTrackSpline final {
public:
    explicit ClosedTrackSpline(std::span<const TrackPoint> points);
    [[nodiscard]] TrackPoint Sample(float normalized_time) const;

private:
    std::vector<TrackPoint> controls_;
};

}  // namespace pal4
