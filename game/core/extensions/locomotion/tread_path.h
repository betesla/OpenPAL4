// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once
#include "pose.h"

namespace pal4::locomotor {

struct Tread {
    // Signed distances along the horizontal heading, relative to root.
    float begin{}, end{}, height{};
    Vec center{};
};

struct TreadPath {
    Tread steps[9]{};
    int count{}, current{}, direction{}; // current contains root; +1 up, -1 down
};

// Probe a bounded window, never extrapolate a fixed staircase from one rise.
// The outermost treads are clipped to the sampled interval and one landing
// stride. All internal edges are measured on the actual visual surface.
inline bool planTreads(TreadPath& out, Vec root, Vec forward, float legLength, const Ground& ground) {
    out = {};
    if (!ground.surface || !root.valid() || !forward.valid() || !(legLength > 1 && legLength < 150))
        return false;
    Vec axis = unit({forward.x, 0, forward.z}, {});
    if (axis.length2() < .9f)
        return false;
    const float stride = std::clamp(.20f * legLength, 5.f, 7.f);
    const float maxRise = std::min(9.f, .30f * legLength);
    constexpr float tolerance = .12f;
    // A sub-step seam (e.g. the scene's narrow slot where the stairs meet the
    // floor) belongs to a level for edge detection, not for foot placement.
    constexpr float seam = 1.16f;
    bool sawSeam = false;
    auto sameLevel = [&](float a, float b) {
        float gap = std::abs(a - b);
        if (gap > seam)
            return false;
        sawSeam |= gap > tolerance;
        return true;
    };
    struct Edge {
        float distance{}, height{};
    };
    struct Side {
        Edge edges[3]{};
        int count{};
        float extent{};
    } behind, ahead;
    auto sample = [&](float distance, float ref, float& y, float range) {
        Vec p = root + axis * distance;
        p.y = ref; // follow the current floor beyond the RW ray's +/-18 range
        Vec normal{};
        return p.valid() && ground.surface(ground.context, p, y, normal) && normal.valid() &&
               unit(normal, {}).y >= .997f && std::abs(y - ref) <= range;
    };
    float base{};
    // The navigation ramp may be farther above a tread than a single rise.
    if (!sample(0, root.y, base, std::min(14.f, .4f * legLength)))
        return false;
    // Most walking frames are on level ground. A monotonic flight cannot
    // have both ends of the window at the same height as its midpoint.
    float farY{};
    if (sample(6 * stride, base, farY, maxRise) && std::abs(farY - base) <= tolerance &&
        sample(-6 * stride, base, farY, maxRise) && std::abs(farY - base) <= tolerance)
        return false;
    int direction = 0;
    float firstRise = 0;
    auto scan = [&](Side& side, int sign) {
        float height = base;
        for (int j = 1; j <= 6; ++j) {
            float distance = j * stride, y{};
            if (!sample(sign * distance, height, y, maxRise)) {
                // The profile might end between the last two probes. Check
                // whether the final level still has room for one footprint.
                if (side.count && side.count < 3) {
                    float tip = side.edges[side.count - 1].distance + stride;
                    if (tip > side.extent && tip < distance && sample(sign * tip, height, y, maxRise) &&
                        std::abs(y - height) <= tolerance)
                        side.extent = tip;
                }
                break;
            }
            if (sameLevel(y, height)) {
                side.extent = distance;
                if (side.count == 3)
                    break;
                continue;
            }
            if (side.count == 3)
                break;
            float rise = std::abs(y - height);
            int sense = (y > height ? sign : -sign);
            if (rise < 1.65f ||
                (direction && (sense != direction || rise < .55f * firstRise || firstRise < .55f * rise)))
                return false;
            if (!direction) {
                direction = sense;
                firstRise = rise;
            }
            // Reject a sloped patch or skipped level inside the bracket.
            float lo = side.extent, hi = distance;
            for (int k = 0; k < 5; ++k) {
                float mid = .5f * (lo + hi), test{};
                if (!sample(sign * mid, height, test, maxRise))
                    return false;
                if (sameLevel(test, height))
                    lo = mid;
                else if (sameLevel(test, y))
                    hi = mid;
                else
                    return false;
            }
            side.edges[side.count++] = {.5f * (lo + hi), y};
            height = y;
            side.extent = distance;
        }
        // A last ray just beyond a riser is evidence for the edge, but not
        // enough space for a shoe. End the preceding tread at that edge.
        if (side.count && side.extent < side.edges[side.count - 1].distance + stride) {
            --side.count;
            side.extent = side.edges[side.count].distance;
        }
        return true;
    };
    if (!scan(behind, -1) || !scan(ahead, 1) || behind.count + ahead.count < 2)
        return false;
    TreadPath path{};
    path.direction = direction;
    auto append = [&](float begin, float end, float height) {
        Tread& step = path.steps[path.count++];
        step = {begin, end, height, root + axis * (.5f * (begin + end))};
        step.center.y = height;
    };
    float begin = -behind.extent;
    for (int j = behind.count - 1; j >= 0; --j) {
        append(begin, -behind.edges[j].distance, behind.edges[j].height);
        begin = -behind.edges[j].distance;
    }
    path.current = path.count;
    float height = base;
    for (int j = 0; j < ahead.count; ++j) {
        append(begin, ahead.edges[j].distance, height);
        begin = ahead.edges[j].distance;
        height = ahead.edges[j].height;
    }
    append(begin, ahead.extent, height);
    for (int i = 1; i + 1 < path.count; ++i) {
        const Tread& t = path.steps[i];
        if (t.end - t.begin < stride || t.end - t.begin > .95f * legLength)
            return false;
    }
    // A long landing must not drag the foot target to the end of the ray.
    const int last = path.count - 1;
    for (int i : {0, last}) {
        Tread& t = path.steps[i];
        const Tread& neighbor = path.steps[i == 0 ? 1 : last - 1];
        float width = neighbor.end - neighbor.begin;
        if (t.end - t.begin <= (sawSeam ? 1.05f : 1.4f) * width)
            continue;
        if (i == 0)
            t.begin = std::max(t.begin, std::min(0.f, t.end - width));
        else
            t.end = std::min(t.end, std::max(0.f, t.begin + width));
        t.center = root + axis * (.5f * (t.begin + t.end));
        t.center.y = t.height;
    }
    if (sawSeam) {
        // Use the broad, flat area of the tread, never the notch itself.
        // Keep measured boundaries unchanged for phase progression.
        for (int i = 0; i < path.count; ++i) {
            Tread& t = path.steps[i];
            float center = .5f * (t.begin + t.end);
            float y{};
            if (!sample(center, t.height, y, seam))
                return false;
            t.center.y = t.height = y;
            if (i == 0 || i == last) {
                // A truncated outer interval may leave the heel over a seam.
                // Nudge towards the wider part of the landing and verify it.
                float outward = i == 0 ? -1.f : 1.f;
                bool fits = false;
                for (float shift : {0.f, .5f, 1.f, 1.5f, 2.f}) {
                    float at = center + outward * shift;
                    if (sample(at - 3.15f, t.height, y, tolerance) &&
                        sample(at + 3.15f, t.height, y, tolerance)) {
                        t.center = t.center + axis * (outward * shift);
                        fits = true;
                        break;
                    }
                }
                if (!fits)
                    return false;
            }
        }
    }
    out = path;
    return true;
}
} // namespace pal4::locomotor
