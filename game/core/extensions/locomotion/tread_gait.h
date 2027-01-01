// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once
#include "tread_path.h"

namespace pal4::locomotor {

// A loaded foot owns one world anchor until the other shoe is down. One
// tread of root travel moves the free foot from the level behind to the
// level ahead. There is no dependency on the phase of the walk source clip.
struct TreadGait {
    struct Frame {
        Vec sole[2]{};
        float load[2]{}, lift[2]{};
        float low{}, lateral{}, factor{};
        Vec axis{}, takeoff{};
        int drivingLeg{-1};
        float extension{};
    };

    bool update(Frame& out, Vec root, Vec facing, Vec right, const Vec* last, float length,
                float dt, bool walking, const Ground& ground) {
        if (!ground.surface || !root.valid() || !facing.valid() || !(length > 20 && length < 50))
            return reset();
        if (live && (facing.dot(axis) < .94f || std::abs((root - start).dot(side)) > length * .21f))
            return reset();

        if (!live) {
            if (!startStep(root, facing, right, last, length, ground, false))
                return reset();
            time = walking ? 0.f : .15f;
            live = true;
        }
        if (walking && resting) {
            if (phase < .999f && stopTime > dt) {
                float distance = (root - start).dot(axis);
                float remaining = std::max(.1f, width - distance);
                width = remaining / std::max(.1f, 1 - phase);
                start = root - axis * (phase * width);
            }
            resting = false;
        }
        if (!walking) {
            // Finish the active lift on stop, rather than freezing mid-air
            // or sliding both soles back to the idle clip.
            if (!resting) {
                resting = true;
                stopFrom = phase;
                stopTime = 0;
            }
            // A single render stall must not consume half of a landing.
            // Continue the final weight transfer over subsequent frames.
            stopTime += std::min(dt, .025f);
            float to = stopFrom < .4f ? 0.f : 1.f;
            phase = stopFrom + (to - stopFrom) * ease(0, .22f, stopTime);
        } else {
            float progress = (root - start).dot(axis);
            // Keep the old anchor for the few centimetres of uncertainty in
            // a ray-bracketed edge. Don't swap twice on opposite sides of it.
            if (progress > width + .16f) {
                if (!startStep(root, facing, right, last, length, ground, true))
                    return reset();
                progress = (root - start).dot(axis);
            }
            // Native input occasionally batches two position updates. Spread
            // that pulse over the swing, without moving the support anchor.
            // Never let the swing fall more than 8% of one tread behind.
            float goal = saturate(progress / width);
            float next = std::min(goal, phase + .055f);
            phase = std::max(phase, std::max(goal - .08f, next));
        }
        time = std::min(.3f, time + dt);
        const int swing = 1 - support;
        const float t = phase;
        const bool up = dest.y >= from.y;
        // Swing toe clears the first lip before forward travel. On descent
        // keep the heel high until it passes the second lip.
        // The top landing is a shorter closing step. Clear its edge before
        // bringing the trailing toe alongside the planted foot.
        bool closing = up && dest.y - anchor.y < 1.5f;
        float horizontal = up ? ease(closing ? .34f : .24f, .935f, t) : ease(.065f, .80f, t);
        float apex = std::max(from.y, dest.y) + .054f * length;
        float y = up ? from.y + (apex - from.y) * ease(.023f, .62f, t) -
                               (apex - dest.y) * ease(.62f, .935f, t)
                     : from.y + (apex - from.y) * ease(.065f, .46f, t) -
                               (apex - dest.y) * ease(.46f, .965f, t);
        out.sole[support] = anchor;
        out.sole[swing] = from + (dest - from) * horizontal;
        out.sole[swing].y = y;
        out.load[support] = 1;
        out.load[swing] = 1 - ease(.02f, .14f, t) * (1 - ease(.86f, .98f, t));
        out.lift[swing] = std::max(0.f, y - (from.y + (dest.y - from.y) * horizontal));
        float lowA = std::min(from.y, anchor.y), lowB = std::min(dest.y, anchor.y);
        out.low = lowA + (lowB - lowA) * ease(0, 1, t);
        if (dest.y > from.y + 1.5f) {
            // Push up through the planted leg before the next touchdown.
            // Squaring the remaining height softens the angular approach
            // to extension (knee flexion falls as sqrt(reach deficit)).
            float remaining = 1 - ease(0, .94f, t);
            out.drivingLeg = support;
            out.extension = 1 - remaining * remaining;
            out.takeoff = from;
        }
        out.factor = ease(0, .145f, time);
        out.axis = axis;
        out.lateral = (support ? 1.f : -1.f) * std::sin(3.14159265f * t) * .031f * length;
        return true;
    }
    bool enabled() const { return live; }
    bool reset() {
        *this = {};
        return false;
    }

  private:
    Vec anchor{}, from{}, dest{}, start{}, axis{}, side{};
    float phase{}, width{}, time{}, stopTime{}, stopFrom{};
    int support{};
    bool live{}, resting{};

    static float ease(float a, float b, float x) {
        float t = saturate((x - a) / (b - a));
        return t * t * (3 - 2 * t);
    }
    static bool fits(const Ground& g, Vec p, Vec forward, float reach) {
        for (float sign : {-1.f, 0.f, 1.f}) {
            float y{};
            Vec n{};
            if (!g.surface(g.context, p + forward * (sign * reach), y, n) ||
                !(std::abs(y - p.y) < .12f) || !(n.y >= .995f))
                return false;
        }
        return true;
    }
    static bool locate(Vec& p, const Ground& g, Vec forward, float length) {
        // Search along the individual shoe lane: the stairs may fan out.
        const float reach = std::clamp(.12f * length, 3.70f, 3.75f);
        for (float off : {0.f, .65f, -.65f, 1.3f, -1.3f, 2.f, -2.f}) {
            Vec test = p + forward * off;
            if (fits(g, test, forward, reach)) {
                p = test;
                return true;
            }
        }
        return false;
    }
    bool startStep(Vec root, Vec facing, Vec right, const Vec* last, float length,
                   const Ground& ground, bool advance) {
        TreadPath path{};
        if (!planTreads(path, root, facing, length, ground))
            return false;
        int k = path.current;
        const Tread& level = path.steps[k];
        if (advance && std::abs(dest.y - level.height) > .25f)
            return false;
        if (!advance && k + 1 == path.count)
            return false;
        axis = facing;
        side = right;
        const float lane = .101f * length;
        if (advance) {
            support = 1 - support;
            from = anchor;
            anchor = dest;
        } else {
            float d[2]{};
            for (int i = 0; i < 2; ++i)
                d[i] = std::abs((last[i] - level.center).dot(axis)) +
                       1.6f * std::abs(last[i].y - level.height);
            support = d[1] < d[0] ? 1 : 0;
            anchor = level.center + side * (support ? lane : -lane);
            if (!locate(anchor, ground, axis, length))
                return false;
            // If the controller is already over the lip, start with the
            // leading shoe down on the next tread. Never squeeze a whole
            // stride into the last few frames before a step boundary.
            from = level.center + side * (support ? -lane : lane);
            if (!locate(from, ground, axis, length))
                return false;
        }
        if (k + 1 < path.count) {
            dest = path.steps[k + 1].center + side * (support ? -lane : lane);
        } else {
            dest = anchor + side * (support ? -2 * lane : 2 * lane);
        }
        if (!locate(dest, ground, axis, length))
            return false;
        start = root + axis * (advance ? level.begin : 0.f);
        width = std::max(.1f, level.end - (advance ? level.begin : 0.f));
        phase = (!advance && width < .54f * (level.end - level.begin)) ? 1.f : 0.f;
        return true;
    }
};
} // namespace pal4::locomotor
