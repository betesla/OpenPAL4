#include "core/tasks/closed_track_spline.h"

#include <array>
#include <cmath>
#include <stdexcept>

namespace pal4 {
namespace {

std::array<double, 4> Basis(double u) {
    const auto square = u * u;
    const auto cube = square * u;
    const auto complement = 1.0 - u;
    return {complement * complement * complement / 6.0,
            (3.0 * cube - 6.0 * square + 4.0) / 6.0,
            (-3.0 * cube + 3.0 * square + 3.0 * u + 1.0) / 6.0,
            cube / 6.0};
}

}  // namespace

ClosedTrackSpline::ClosedTrackSpline(std::span<const TrackPoint> points) {
    if (points.size() < 4)
        throw std::invalid_argument("closed track spline requires four points");

    // At knot i a uniform cubic has weights (1,4,1)/6. Solve the periodic
    // system for its control points. Removing the corner entries leaves a
    // tridiagonal system plus one rank-one correction; the fourth column is
    // the right-hand side for that correction.
    constexpr double gamma = -4.0;
    const auto count = points.size();
    std::vector<double> diagonal(count, 4.0);
    diagonal.front() -= gamma;
    diagonal.back() -= 1.0 / gamma;
    std::vector<std::array<double, 4>> rhs(count);
    rhs.front()[3] = gamma;
    rhs.back()[3] = 1.0;
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(points[i][axis]))
                throw std::invalid_argument("nonfinite closed track point");
            rhs[i][axis] = 6.0 * points[i][axis];
        }
    }
    for (std::size_t i = 1; i < count; ++i) {
        const auto factor = 1.0 / diagonal[i - 1];
        diagonal[i] -= factor;
        for (std::size_t column = 0; column < 4; ++column)
            rhs[i][column] -= factor * rhs[i - 1][column];
    }
    for (std::size_t i = count; i-- > 0;) {
        for (std::size_t column = 0; column < 4; ++column) {
            if (i + 1 < count)
                rhs[i][column] -= rhs[i + 1][column];
            rhs[i][column] /= diagonal[i];
        }
    }
    controls_.resize(count);
    const auto correction = 1.0 + rhs.front()[3] + rhs.back()[3] / gamma;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto factor = (rhs.front()[axis] + rhs.back()[axis] / gamma) / correction;
        for (std::size_t i = 0; i < count; ++i)
            controls_[i][axis] = static_cast<float>(rhs[i][axis] - factor * rhs[i][3]);
    }
}

TrackPoint ClosedTrackSpline::Sample(float normalized_time) const {
    if (!(normalized_time >= 0.0f && normalized_time <= 1.0f))
        throw std::out_of_range("closed track time is outside [0, 1]");
    const auto count = controls_.size();
    const auto curve_position =
        static_cast<double>(normalized_time) * static_cast<double>(count);
    const auto segment = static_cast<std::size_t>(curve_position);
    constexpr double resolution = 256.0;
    const auto table_position =
        (curve_position - static_cast<double>(segment)) * resolution;
    const auto entry = std::floor(table_position);
    const auto lower = Basis(entry / resolution);
    const auto upper = Basis((entry + 1.0) / resolution);
    const auto fraction = table_position - entry;
    TrackPoint point{};
    for (std::size_t axis = 0; axis < point.size(); ++axis) {
        double value = 0.0;
        for (std::size_t k = 0; k < lower.size(); ++k) {
            const auto weight = lower[k] + (upper[k] - lower[k]) * fraction;
            value += controls_[(segment + count - 1 + k) % count][axis] * weight;
        }
        point[axis] = static_cast<float>(value);
    }
    return point;
}

}  // namespace pal4
