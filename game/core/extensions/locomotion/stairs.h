// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once

#include "pose.h"

namespace pal4::locomotor {

// Per controlled actor, in world units. Call reset on a scene/actor change.
class Stairs {
    struct Point {
        float y{};
        Vec n{};
        bool tread() const { return n.y >= .95f; }
    };

    static Point probe(const Ground& ground, Vec p) noexcept {
        float height{};
        Vec n{};
        if (!p.valid() || !ground.surface(ground.context, p, height, n) ||
            !(std::abs(height - p.y) <= 18.01f) || !n.valid() || n.length2() < .5f)
            return {};
        return {height, unit(n, {})};
    }

    enum class Evidence { unavailable, clear, stairs };

    static Evidence flight(Vec root, Vec heading, const Ground& ground, Point center) noexcept {
        // Two coarse spans ahead, one behind. Subdivide only spans that
        // could contain an edge (or run out of geometry part way through).
        constexpr float gap = 7.f;
        constexpr float minRise = 1.65f;
        auto at = [&](int i, float ref) {
            Vec p = root + heading * ((i - 2) * gap);
            p.y = ref;
            return probe(ground, p);
        };
        Point samples[7]{};
        samples[2] = center;
        samples[0] = at(0, root.y);
        samples[4] = at(4, root.y);
        if (samples[4].tread())
            samples[6] = at(6, samples[4].y);
        for (int i : {1, 3, 5}) {
            const auto& a = samples[i - 1];
            const auto& b = samples[i + 1];
            if ((a.tread() || b.tread()) && (!a.tread() || !b.tread() || std::abs(b.y - a.y) >= minRise))
                samples[i] = at(i, i == 5 ? a.y : root.y);
            else if (a.tread() && b.tread())
                samples[i] = a; // same level, no extra query on flat ground
        }

        // Reject continuous inclines, even when their change in height is
        // comparable to a step. Require two discrete rises in the same sense.
        if (!samples[1].tread() && !samples[3].tread())
            return Evidence::unavailable;
        float previous{};
        for (int i = 1; i < 7; ++i) {
            const auto& a = samples[i - 1];
            const auto& b = samples[i];
            if (!a.tread() || !b.tread()) {
                previous = 0;
                continue;
            }
            const float dy = b.y - a.y;
            const float delta = std::abs(dy);
            if (delta < minRise)
                continue;
            const float slope = -.5f * gap * (heading.dot(a.n) / a.n.y + heading.dot(b.n) / b.n.y);
            if (delta > 9.f || std::abs(dy - slope) < .65f * delta) {
                previous = 0;
                continue;
            }
            const float prior = std::abs(previous);
            if (dy * previous > 0 && std::min(delta, prior) >= .45f * std::max(delta, prior))
                return Evidence::stairs;
            previous = dy;
        }
        return Evidence::clear;
    }

    Vec direction_{}, lastFlight_{};
    bool active_{};

  public:
    void reset() noexcept { *this = {}; }

    bool update(Vec root, Vec direction, const Ground& ground) noexcept {
        if (!root.valid() || !direction.valid() || !ground.surface) {
            reset();
            return false;
        }
        const Point center = probe(ground, root);
        if (!center.tread()) {
            reset();
            return false;
        }
        direction.y = 0;
        Vec heading = unit(direction, direction_);
        Evidence evidence;
        if (heading.length2() == 0) {
            // No previous heading on a stationary spawn. Try both axes.
            heading = {1, 0, 0};
            evidence = flight(root, heading, ground, center);
            if (evidence != Evidence::stairs) {
                heading = {0, 0, 1};
                evidence = flight(root, heading, ground, center);
            }
        } else {
            evidence = flight(root, heading, ground, center);
        }
        if (evidence == Evidence::stairs) {
            lastFlight_ = root;
            active_ = true;
        } else if (evidence == Evidence::unavailable || (root - lastFlight_).length2() > 7.f * 7.f ||
                   heading.dot(direction_) <= 0.f) {
            active_ = false;
        }
        if (evidence == Evidence::stairs || direction.length2() > 1.e-12f)
            direction_ = heading;
        return active_;
    }
};
} // namespace pal4::locomotor
