// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "feet.h"

namespace pal4::locomotor {
namespace {
constexpr Vec up{0, 1, 0};

Vec flat(Vec v) { return {v.x, 0, v.z}; }
Vec reject(Vec v, Vec n) { return v - n * v.dot(n); }
float ramp(float a, float b, float x) {
    float t = saturate((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

// Shortest arc in world space, without assumptions about bone-local axes.
struct Arc {
    Vec axis{};
    float angle{};
    Arc() = default;
    Arc(Vec a, Vec b) {
        Vec c = a.cross(b);
        float s = c.length();
        if (s > 1.e-6f) {
            axis = c / s;
            angle = std::atan2(s, a.dot(b));
        }
    }
    Vec operator()(Vec v) const { return angle == 0 ? v : rotate(v, axis, angle); }
    void apply(Matrix& m) const {
        m.right = (*this)(m.right);
        m.up = (*this)(m.up);
        m.at = (*this)(m.at);
    }
};

struct Plane {
    Vec center{}, normal{up};
    float height(Vec p) const { return center.y - flat(p - center).dot(normal) / normal.y; }
};

// Use the normal of the actual tread, not a ramp through two stair edges.
// Height-only providers get two extra lateral probes to recover cross-slope.
bool probeSole(const Ground& g, Vec center, Vec span, float length, Plane& plane) {
    Vec side = unit(flat(span).cross(up), {1, 0, 0}) * (.046f * length);
    Vec offsets[5] = {{}, -span, span, -side, side};
    float h[5]{};
    Vec n[5]{};
    bool ok[5]{};
    int best = -1;
    int count = 3;
    for (int j = 0; j < count; ++j) {
        Vec probe = center + offsets[j];
        bool hit = g.surface ? g.surface(g.context, probe, h[j], n[j]) : g.sample(g.context, probe, h[j]);
        if (!hit || !(std::abs(h[j] - center.y) < length * .33f))
            continue;
        ok[j] = true;
        if (best < 0 || h[j] > h[best])
            best = j;
        if (!n[j].valid() || n[j].y < .68f) {
            n[j] = {};
            count = 5;
        }
    }
    if (best < 0)
        return false;
    Vec normal = n[best];
    if (normal.y == 0) {
        // A discontinuous height triplet is a step, not a slope.
        auto slope = [&](int a, int b, Vec arm) {
            if (!ok[0] || !ok[a] || !ok[b] || std::abs(h[a] + h[b] - 2 * h[0]) > .019f * length)
                return Vec{};
            return arm * ((h[a] - h[b]) / std::max(.01f, 2 * arm.length2()));
        };
        normal = up + slope(1, 2, span) + slope(3, 4, side);
    }
    // Limit ankle roll/pitch even if a ray hits a beveled riser.
    Vec gradient = flat(normal) / normal.y;
    if (gradient.length2() > .49f)
        gradient = unit(gradient, {}) * .7f;
    plane.normal = unit(up + gradient, up);
    plane.center = center;
    plane.center.y = h[best] + offsets[best].dot(gradient);
    for (int j = 0; j < count; ++j)
        if (ok[j])
            plane.center.y = std::max(plane.center.y, h[j] + offsets[j].dot(gradient));
    return true;
}

struct Goal {
    Plane plane{};
    Vec target{};
    Arc tilt{};
    float yaw{}, length{}, stance{}, swingFloor{}, reachLimit{}, guided{};
    bool valid{};
    Vec orient(Vec v) const { return tilt(yaw == 0 ? v : rotate(v, up, yaw)); }
    float error(const Matrix& m, const Leg& leg) const {
        Vec heel = m.point(leg.heelLocal), ball = m.point(leg.ballLocal);
        return std::max(std::abs(heel.y - plane.height(heel)), std::abs(ball.y - plane.height(ball)));
    }
};

// Limit a sudden change of support height during walk. Prefer the previous
// tread to clipping the new riser, but always leave the foot free to clear it.
void approachTread(Goal& goal, Vec hip, Vec knee, Vec ankle, Vec soleOffset, Vec newHalf, Vec lastSole,
                   float kneeAngle, float rootY, float dt, const Ground& ground) {
    float a = (knee - hip).length();
    float b = (knee - ankle).length();
    auto reach = [&](float angle) {
        return std::sqrt(std::max(0.f, a * a + b * b + 2 * a * b * std::cos(angle)));
    };
    float rate = 19.f * dt;
    float minD = reach(std::min(3.14f, kneeAngle + rate));
    float maxD = reach(std::max(0.f, kneeAngle - rate));
    if ((goal.target - hip).length() < minD) {
        // Take off on the previous tread before clearing a new riser.
        Vec shift = flat(lastSole - (goal.target + soleOffset));
        if (shift.length() < .26f * goal.length && ground.surface) {
            Vec center = goal.target + soleOffset + shift;
            center.y = rootY;
            Plane prior{};
            if (probeSole(ground, center, flat(newHalf), goal.length, prior)) {
                float required = prior.center.y +
                                 std::abs(newHalf.dot(prior.normal) / prior.normal.y) -
                                 soleOffset.y;
                float limited =
                    hip.y - std::sqrt(std::max(
                                0.f, minD * minD - flat(goal.target + shift - hip).length2()));
                if (required < goal.target.y - .7f && limited < goal.target.y) {
                    goal.target = goal.target + shift;
                    goal.target.y = std::max(limited, required);
                    goal.plane = prior;
                }
            }
        }
    }
    if ((goal.target - hip).length() > maxD) {
        float limited =
            hip.y - std::sqrt(std::max(0.f, maxD * maxD - flat(goal.target - hip).length2()));
        goal.target.y += std::clamp(limited - goal.target.y, 0.f, 1.3f);
    }
}

void solve(Matrix* pose, const Rig& rig, const Leg& leg, const Goal& goal, Vec forward, Vec& lastPole,
           float& error) {
    Matrix& hip = pose[leg.thigh];
    Matrix& knee = pose[leg.calf];
    Matrix& ankle = pose[leg.foot];
    Vec a = knee.pos - hip.pos, b = ankle.pos - knee.pos;
    const float upper = a.length(), lower = b.length();
    // Recheck physical bounds after the world-space pelvis translation.
    // A stationary ankle still needs solving if the leg is at full extension.
    float minReach = std::abs(upper - lower) + .001f;
    float maxReach = std::max(minReach, std::min(upper + lower, goal.reachLimit));
    float distance = (goal.target - hip.pos).length();
    float d = std::clamp(distance, minReach, maxReach);
    if (d == distance && (goal.target - ankle.pos).length2() < 1.e-8f && goal.yaw == 0 &&
        goal.tilt.angle == 0) {
        error = goal.error(ankle, leg);
        return;
    }
    Vec axis = unit(a + b, -up);
    Vec dir = unit(goal.target - hip.pos, axis);

    // Project the *animated* knee bend first. Projecting the knee directly
    // onto the new axis can flip a nearly straight leg when the target moves.
    Vec bend = reject(a, axis);
    Vec side = unit(dir.cross(up), {0, 0, 1});
    Vec fallback = unit(reject(lastPole, dir), unit(reject(forward, dir), side));
    Vec pole = unit(reject(bend, dir), fallback);
    float confidence = ramp(.012f, .060f, bend.length() / goal.length);
    // A near-straight clip can have its knee just behind the hip-ankle axis.
    // Do not amplify that subpixel sign change into a backwards knee.
    confidence *= ramp(-.2f, .45f, pole.dot(fallback));
    pole = unit(fallback * (1 - confidence) + pole * confidence, fallback);
    if (goal.guided > 0)
        pole = unit(pole * (1 - goal.guided) + unit(reject(forward, dir), fallback) * goal.guided, fallback);
    lastPole = pole;

    // Factored triangle area avoids cancellation near extension and on
    // unusually disproportionate chains.
    float sum = upper + lower, diff = upper - lower;
    float along = .5f * (d + diff * sum / d);
    float area = (sum - d) * (sum + d) * (d - diff) * (d + diff);
    float out = std::sqrt(std::max(0.f, area)) / (2 * d);
    Vec newKnee = hip.pos + dir * along + pole * out;
    Vec newAnkle = hip.pos + dir * d;
    Arc(a / upper, unit(newKnee - hip.pos, -up)).apply(hip);
    Arc(b / lower, unit(newAnkle - newKnee, -up)).apply(knee);
    knee.pos = newKnee;

    // Keep baked toe animation, including Toe01/Toe02. Do not bend skirt
    // branches hanging off the thigh or spine with the leg.
    Vec oldAnkle = ankle.pos;
    for (int j = leg.foot; j < rig.count; ++j)
        if (rig.below(j, leg.foot)) {
            Matrix& m = pose[j];
            m.pos = newAnkle + goal.orient(m.pos - oldAnkle);
            m.right = goal.orient(m.right);
            m.up = goal.orient(m.up);
            m.at = goal.orient(m.at);
        }
    error = goal.error(ankle, leg);
}
} // namespace

bool Feet::placeTreads(Matrix* pose, const Rig& rig, Vec root, Vec forward, Vec right, float dt,
                       float weight, bool walking, const Ground& ground) {
    Vec last[2]{}, hips{};
    Goal goals[2]{};
    float length = 0;
    for (int i = 0; i < 2; ++i) {
        const Leg& leg = rig.legs[i];
        if (leg.thigh < 0 || leg.calf <= leg.thigh || leg.foot <= leg.calf || leg.foot >= rig.count)
            return false;
        Vec h = pose[leg.thigh].pos, k = pose[leg.calf].pos;
        const Matrix& foot = pose[leg.foot];
        float a = (h - k).length(), b = (k - foot.pos).length();
        if (!(a > .1f && b > .1f && a + b > 20 && a + b < 50))
            return false;
        goals[i].length = a + b;
        length += (a + b) * .5f;
        hips = hips + h * .5f;
        last[i] = track[i].kneeReady ? track[i].lastSole : foot.point((leg.heelLocal + leg.ballLocal) * .5f);
    }
    TreadGait::Frame frame{};
    if (!treads.update(frame, root, forward, right, last, length, dt, walking, ground))
        return false;

    // Set the leg plane from the staircase, not the alternating nearly
    // straight frames in the original flat-ground walk.
    Vec shift = (flat(root - hips) + right * frame.lateral) * (weight * frame.factor);
    float ceiling = 1000, shoe = 0;
    float driveStart{}, driveEnd{};
    bool ascending = frame.drivingLeg >= 0;
    for (int i = 0; i < 2; ++i) {
        const Leg& leg = rig.legs[i];
        const Matrix& foot = pose[leg.foot];
        Goal& goal = goals[i];
        Vec heel = foot.point(leg.heelLocal), ball = foot.point(leg.ballLocal);
        Vec mid = (heel + ball) * .5f;
        Vec sole = unit(reject(foot.pos - mid, unit(ball - heel, forward)), up);
        Vec heading = unit(flat(Arc(sole, up)(ball - heel)), forward);
        goal.yaw = std::atan2(heading.cross(frame.axis).y, heading.dot(frame.axis)) * weight;
        goal.tilt = Arc(rotate(sole, up, goal.yaw), up);
        goal.tilt.angle *= weight;
        Vec offset = goal.orient(mid - foot.pos);
        Vec center = frame.sole[i];
        if (track[i].kneeReady && frame.factor < 1)
            center = last[i] + (center - last[i]) * frame.factor;
        Vec span = goal.orient(ball - heel) * .5f;
        Vec query = center;
        // the scene's navigation ramp is up to 10 units above a tread;
        // trailing support is another level below it. Probe around the
        // measured shoe rather than losing the whole gait at a riser.
        query.y = std::min(center.y, root.y);
        if (!probeSole(ground, query, flat(span), goal.length, goal.plane))
            return false;
        const float floor = goal.plane.center.y + std::abs(span.dot(goal.plane.normal) / goal.plane.normal.y);
        center.y = std::max(center.y, floor);
        goal.target = foot.pos + (center - offset - foot.pos) * weight;
        goal.reachLimit = goal.length * (1 - (ascending ? .0007f : .012f) * weight);
        goal.guided = weight;
        shoe -= offset.y * .5f;
        Vec hip = pose[leg.thigh].pos + shift;
        float d = flat(goal.target - hip).length2();
        float reach = goal.length * (1 - (ascending ? .0011f : .018f) * weight);
        if (ascending) {
            // Anchor the previous and next top-of-stance heights in world
            // space. Include each shoe's ankle offset and horizontal reach.
            // The free shoe must not lift the trunk during its swing.
            bool driving = i == frame.drivingLeg;
            Vec base = (driving ? frame.sole[i] : frame.takeoff) - offset;
            float horizontal2 = flat(base - hip).length2();
            float rise = std::sqrt(std::max(0.f, reach * reach - horizontal2));
            if (driving)
                driveEnd = base.y + rise - hip.y;
            else
                driveStart = base.y + rise - hip.y;
        }
        ceiling = std::min(ceiling, goal.target.y + std::sqrt(std::max(0.f, reach * reach - d)) - hip.y);
    }
    // Follow the lower tread on descent; push off the planted leg on ascent.
    // Clamp the trunk against both leg lengths, never lifting a planted
    // foot to chase a pelvis that still follows the previous height.
    float ideal = (frame.low + shoe + .956f * length - hips.y) * weight;
    if (ascending) {
        // When entering from a level stance there is no lower supporting
        // tread. Leave a soft standing knee before the initial push.
        if (std::abs(frame.sole[frame.drivingLeg].y - frame.takeoff.y) < 1.5f)
            driveStart = driveEnd - .017f * length;
        ideal = (driveStart + (driveEnd - driveStart) * frame.extension) * weight;
    }
    float smoothed = pelvisShift + (ideal - pelvisShift) * frame.factor;
    shift.y = std::clamp(std::min(smoothed, ceiling), -.405f * length * weight, .16f * length * weight);
    pelvisShift = shift.y;
    sway = shift.dot(right);
    turnBlend = turnPhase = stairTime = 0;
    for (int j = 0; j < rig.count; ++j)
        pose[j].pos = pose[j].pos + shift;
    for (int i = 0; i < 2; ++i) {
        const Leg& leg = rig.legs[i];
        const Goal& g = goals[i];
        Track& t = track[i];
        contact[i] = lock[i] = weight * frame.load[i];
        tilt[i] = 0;
        stepLift[i] = weight * frame.lift[i];
        t = {};
        solve(pose, rig, leg, g, unit(frame.axis + right * (i ? .06f : -.06f), frame.axis),
              t.pole, residual[i]);
        t.lastSole = pose[leg.foot].point((leg.heelLocal + leg.ballLocal) * .5f);
        t.kneeReady = true;
    }
    return true;
}

float Feet::Track::hold(Vec mid, Vec direction, float len, float stance, float steady, float travel) {
    float slip = sampled && travel > 0 ? flat(mid - previous).length() / travel : 0;
    float still = steady * (1 - ramp(.58f, 1.15f, slip));
    if (stance < .28f || still < .1f)
        planted = releasing = false;
    if (!planted && !releasing && stance > .76f && still > .68f) {
        anchor = mid;
        heading = direction;
        planted = true;
    }
    float drift = flat(anchor - mid).length() / len;
    if (planted && drift > .19f) {
        planted = false;
        releasing = true; // wait for a genuine phase change before relatching
    }
    previous = mid;
    if (!planted)
        return 0;
    return ramp(.28f, .9f, stance) * ramp(.1f, .99f, still) * (1 - ramp(.09f, .19f, drift));
}

float Feet::pivotStep(float turnRate, float dt, bool moving) {
    // One change of support per ~32 degrees, capped for very quick reversals.
    // Keep the phase on stop and fade out instead of snapping both feet down.
    float pivot = moving ? 0 : ramp(.2f, 1.45f, std::abs(turnRate));
    if (turnBlend < .01f) {
        firstSide = turnRate > 0 ? 1.f : -1.f;
        turnPhase = 0;
    }
    if (pivot > 0) {
        float cadence = std::min(std::abs(turnRate) * 5.625f, 15.708f);
        turnPhase = std::fmod(turnPhase + cadence * dt, 6.2831853f);
    }
    turnBlend += (pivot - turnBlend) * (1 - std::exp(-dt * (pivot > turnBlend ? 24.f : 27.f)));
    return std::sin(turnPhase) * firstSide;
}

void Feet::apply(Matrix* pose, const Rig& rig, Vec root, Vec forward, float dt, float speed, float turnRate,
                 float weight, bool moving, const Ground& ground, bool walking) {
    if (!pose || rig.count <= 0 || rig.count > capacity || !root.valid() || !forward.valid() ||
        !std::isfinite(turnRate) || !std::isfinite(dt) || !(weight > 0) ||
        (!ground.sample && !ground.surface)) {
        *this = Feet{};
        return;
    }
    if (!(dt > 0 && dt < .2f) || (root - lastRoot).length() > 24.f)
        *this = Feet{};
    forward = unit(flat(forward), {0, 0, 1});
    weight = saturate(weight);
    dt = std::clamp(dt, .001f, .1f);
    float turning = std::abs(turnRate);
    if (active) {
        turning = std::max(turning, (forward - lastForward).length() / dt);
        float yaw = std::atan2(lastForward.cross(forward).y, lastForward.dot(forward));
        for (Track& t : track)
            t.pole = rotate(t.pole, up, yaw);
    }
    // The original clumps have +X on the character's left. Determine the
    // physical side from the hips rather than assuming a model handedness.
    Vec right = up.cross(forward);
    int leftHip = rig.legs[0].thigh, rightHip = rig.legs[1].thigh;
    if (leftHip >= 0 && leftHip < rig.count && rightHip >= 0 && rightHip < rig.count &&
        right.dot(pose[rightHip].pos - pose[leftHip].pos) < 0) {
        right = -right;
        turnRate = -turnRate;
    }
    bool stride = walking && moving && speed < 95.f;
    if ((stride || (!moving && (!active || treads.enabled()))) && turning < .75f &&
        (!active || (root - lastRoot).dot(forward) >= -.08f) &&
        placeTreads(pose, rig, root, forward, right, dt, weight, stride, ground)) {
        active = true;
        lastRoot = root;
        lastForward = forward;
        return;
    }
    treads.reset();
    float phase = pivotStep(turnRate, dt, moving);
    float steady = (1 - ramp(.45f, 2.2f, turning)) * (1 - turnBlend);

    Goal goals[2]{};
    float total = 0, preferred = 0, ceiling = 1000, limit = 1000;
    for (int i = 0; i < 2; ++i) {
        const Leg& leg = rig.legs[i];
        Track& t = track[i];
        Goal& goal = goals[i];
        contact[i] = lock[i] = tilt[i] = residual[i] = stepLift[i] = 0;
        if (leg.thigh < 0 || leg.calf <= leg.thigh || leg.foot <= leg.calf || leg.foot >= rig.count) {
            t = {};
            continue;
        }
        const Matrix& foot = pose[leg.foot];
        Vec hip = pose[leg.thigh].pos, knee = pose[leg.calf].pos;
        float a = (hip - knee).length(), b = (knee - foot.pos).length();
        float len = a + b;
        Vec heel = foot.point(leg.heelLocal), ball = foot.point(leg.ballLocal);
        Vec mid = (heel + ball) * .5f;
        if (!(a > .1f && b > .1f && len < 150) || !mid.valid() || (ball - heel).length2() < .01f) {
            t = {};
            continue;
        }

        // Infer phase only from the unmodified clip relative to its root.
        // Terrain is deliberately absent from this test: an ascending step
        // must not turn a swinging foot into a planted foot.
        float lift = (mid.y - root.y) / len;
        float roll = std::abs(unit(ball - heel, forward).y);
        float stance = (1 - ramp(.026f, .075f, lift)) * (1 - ramp(.20f, .55f, roll));
        // 106's walk right shoe rises only ~2.24 units. Its forward recovery
        // relative to the actor, not just height, identifies the swing.
        if (moving && t.sampled) {
            Vec recovery = (mid - t.previous) - (root - lastRoot);
            float advance = recovery.dot(forward) / (dt * len);
            stance *= 1 - ramp(.18f, .9f, advance) * ramp(.008f, .038f, lift);
        }
        Vec heading = unit(flat(ball - heel), forward);
        float travel = moving ? dt * std::max(len * .65f, speed) : 0;
        float hold = t.hold(mid, heading, len, stance, steady, travel);
        Vec offset = flat(t.anchor - mid);
        Vec center = mid + offset * (weight * hold);
        // Hold the bearing foot through touchdown. Release its anchor only
        // during the following lift, not abruptly at the end of support.
        float bearing = (i == 0 ? phase : -phase);
        if (!moving && turnBlend > .01f && stance > .7f) {
            if (bearing > 0 && !t.pivotSupport) {
                t.pivotAnchor = mid;
                t.pivotRelease = 1;
            }
            t.pivotSupport = bearing > 0;
            t.pivotRelease = std::min(t.pivotRelease, ramp(-.99f, 0.f, bearing));
            Vec drift = flat(t.pivotAnchor - mid);
            float w = turnBlend * t.pivotRelease * weight;
            center = center + drift * (w / std::max(1.f, drift.length() / (.09f * len)));
        } else {
            t.pivotSupport = false;
            t.pivotRelease = 0;
        }
        center.y = root.y;
        Vec span = flat(ball - heel) * .5f;
        if (!probeSole(ground, center, span, len, goal.plane)) {
            t = {};
            continue;
        }
        Plane& plane = goal.plane;
        float response = t.sampled ? 1 - std::exp(-32.f * dt) : 1;
        t.normal = unit(t.normal * (1 - response) + plane.normal * response, up);
        // Smooth the descent; an upward step is a hard contact constraint.
        float settle = t.sampled ? 1 - std::exp(-(32.f + 28.f * stance) * dt) : 1;
        t.floor = std::max(plane.center.y, t.floor + (plane.center.y - t.floor) * settle);
        t.sampled = true;

        goal.valid = true;
        goal.length = len;
        contact[i] = stance * weight;
        // Complete the last part of the landing before full weight transfer.
        // Keep the measured contact confidence separate for QA and locking.
        stance = ramp(0.f, .94f, stance);
        goal.stance = stance;
        goal.yaw = std::clamp(std::atan2(heading.cross(t.heading).y, heading.dot(t.heading)), -.32f, .32f) *
                   hold * weight;
        Vec sole = unit(reject(foot.pos - mid, unit(ball - heel, heading)), up);
        goal.tilt = Arc(rotate(sole, up, goal.yaw), t.normal);
        goal.tilt.angle = std::min(goal.tilt.angle, .76f) * stance * weight;
        Vec midOffset = goal.orient(mid - foot.pos);
        Vec half = goal.orient(ball - heel) * .5f;
        // In swing, keep the authored clearance. Only lift to avoid an
        // actual obstacle; never pull the foot down to an approaching step.
        float clearance = std::abs(half.dot(t.normal) / t.normal.y);
        goal.swingFloor = plane.center.y + std::abs(half.dot(plane.normal) / plane.normal.y) - midOffset.y;
        float correction = std::max(t.floor + clearance - midOffset.y, goal.swingFloor) - foot.pos.y;
        goal.target = center - midOffset;
        goal.target.y = foot.pos.y + weight * stance * correction;
        lock[i] = hold * weight;
        tilt[i] = std::acos(std::clamp(t.normal.y, 0.f, 1.f));

        total += stance;
        preferred += stance * (goal.target.y - foot.pos.y);
        limit = std::min(limit, len * weight);
    }

    float support = std::min(goals[0].stance, goals[1].stance);
    // walk only: separate a staircase from a continuous ramp by its level treads.
    bool stairs = walking && speed < 105.f && active && goals[0].valid && goals[1].valid &&
                  goals[0].plane.normal.y > .998f && goals[1].plane.normal.y > .998f &&
                  (std::abs(root.y - lastRoot.y) > .04f ||
                   std::abs(goals[0].plane.center.y - goals[1].plane.center.y) > .8f);
    if ((moving && !walking) || std::abs(turnRate) > .6f)
        stairTime = 0;
    else
        stairTime = stairs ? .2f : std::max(0.f, stairTime - dt);
    sway = -phase * turnBlend * support * .018f * limit;
    Vec transfer = right * sway;
    for (int i = 0; i < 2; ++i)
        if (goals[i].valid) {
            Goal& goal = goals[i];
            float len = goal.length, stance = goal.stance;
            float wave = std::max(0.f, i == 0 ? -phase : phase);
            float stepping = wave * wave * turnBlend * support;
            stepLift[i] = .055f * len * weight * stepping;
            goal.target.y += stepLift[i];
            contact[i] *= 1 - stepping;
            Vec unshifted = pose[rig.legs[i].thigh].pos;
            Vec hip = unshifted + transfer;
            float horizontal = flat(goal.target - hip).length2();
            // Plan the pelvis against the *landing* position, not the raised
            // ankle. Do not let a straight C01 pose erase the flex reserve.
            float radius = len * (1 - weight * (moving ? (stairTime > 0 ? .012f : .003f) : .013f));
            float reach = goal.target.y - stepLift[i] +
                          std::sqrt(std::max(0.f, radius * radius - horizontal)) - hip.y;
            float loaded = ramp(.08f, .86f, stance);
            goal.reachLimit = len * (1 - weight * (stairTime > 0 && moving ? .0025f + .001f * loaded
                                                                 : loaded * (moving ? .0004f : .005f)));
            ceiling = std::min(ceiling, reach * loaded + len * .18f * (1 - loaded));
        }

    // Translate the complete visual hierarchy once, never the actor/collision root.
    float ideal = std::min(.52f * preferred / std::max(1.f, total), ceiling);
    ideal = std::clamp(ideal, -.22f * limit, .14f * limit);
    // Follow a lowering support leg faster than the subsequent upward recoil.
    // Rate-limit large drops so a single spurious face cannot jerk the pelvis.
    float rate = ideal < pelvisShift ? 37.f : 15.f;
    float shift = (ideal - pelvisShift) * (1 - std::exp(-rate * dt));
    pelvisShift = active ? pelvisShift + std::clamp(shift, -3.8f * dt * limit, 2.5f * dt * limit) : ideal;
    if (!goals[0].valid && !goals[1].valid)
        pelvisShift = 0;
    transfer.y = pelvisShift;
    for (int j = 0; j < rig.count; ++j)
        pose[j].pos = pose[j].pos + transfer;
    for (int i = 0; i < 2; ++i)
        if (goals[i].valid) {
            Goal& goal = goals[i];
            float swingY = pose[rig.legs[i].foot].pos.y;
            goal.target.y +=
                (1 - goal.stance) * (pelvisShift + weight * std::max(0.f, goal.swingFloor - swingY));
            // The final foot can end up on a different tread: rotating the
            // sole or clamping the reach of a straight leg changes its XZ.
            // Retest the predicted footprint before committing the leg.
            const Leg& leg = rig.legs[i];
            const Matrix& ankle = pose[leg.foot];
            Vec hip = pose[leg.thigh].pos;
            Vec travel = goal.target - hip;
            Vec predicted = hip + unit(travel, -up) * std::min(travel.length(), goal.reachLimit);
            Vec newHalf = goal.orient(ankle.vector(leg.ballLocal - leg.heelLocal)) * .5f;
            Vec soleOffset = goal.orient(ankle.vector(leg.ballLocal + leg.heelLocal)) * .5f;
            Vec mid = predicted + soleOffset;
            Vec oldHalf = ankle.vector(leg.ballLocal - leg.heelLocal) * .5f;
            if (ground.surface && (flat(mid - goal.plane.center).length2() > .0025f ||
                                   flat(newHalf - oldHalf).length2() > .0025f)) {
                Plane finalPlane{};
                Vec center{mid.x, root.y, mid.z};
                if (probeSole(ground, center, flat(newHalf), goal.length, finalPlane)) {
                    float floorY = finalPlane.center.y +
                                   std::abs(newHalf.dot(finalPlane.normal) / finalPlane.normal.y);
                    float required = floorY - mid.y;
                    if (required > .025f) {
                        goal.target.y = std::max(goal.target.y, predicted.y + required * weight);
                        goal.plane = finalPlane;
                    }
                }
            }
            Track& t = track[i];
            if (t.kneeReady && stairTime > 0 && weight > .5f)
                approachTread(goal, hip, pose[leg.calf].pos, ankle.pos, soleOffset, newHalf, t.lastSole,
                              t.kneeAngle, root.y, dt, ground);
            solve(pose, rig, leg, goal, forward, track[i].pole, residual[i]);
            Vec a = pose[leg.calf].pos - hip;
            Vec b = ankle.pos - pose[leg.calf].pos;
            t.kneeAngle = std::atan2(a.cross(b).length(), a.dot(b));
            t.lastSole = ankle.pos + soleOffset;
            t.kneeReady = true;
        }
    lastRoot = root;
    lastForward = forward;
    active = goals[0].valid || goals[1].valid;
}
} // namespace pal4::locomotor
