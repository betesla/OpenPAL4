// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "motion.h"
#include "attachments.h"

namespace pal4::locomotor {
Matrix compose(const Matrix& p, Matrix m) {
    m.pos = p.point(m.pos);
    m.right = p.vector(m.right);
    m.up = p.vector(m.up);
    m.at = p.vector(m.at);
    return m;
}
Matrix relative(const Matrix& p, Matrix m) {
    m.pos = p.inverseVector(m.pos - p.pos);
    m.right = p.inverseVector(m.right);
    m.up = p.inverseVector(m.up);
    m.at = p.inverseVector(m.at);
    return m;
}
bool rigid(const Matrix& m) {
    return m.pos.valid() && std::abs(m.right.length2() - 1) < .012f &&
           std::abs(m.up.length2() - 1) < .012f && std::abs(m.at.length2() - 1) < .012f &&
           std::abs(m.right.dot(m.up)) < .012f && (m.right.cross(m.up) - m.at).length2() < .0005f;
}
namespace {
constexpr Vec vertical{0, 1, 0};
float ease(float v) {
    v = saturate(v);
    return v * v * (3 - 2 * v);
}
float approach(float old, float target, float dt, float rate) {
    return old + (target - old) * (1 - std::exp(-dt * rate));
}
struct Quat {
    Vec v;
    float w;
    Vec transform(Vec a) const {
        Vec b = v.cross(a) * 2.f;
        return a + b * w + v.cross(b);
    }
};
// Pick the largest diagonal near a half-turn: extracting just the trace
// loses the axis precisely on abrupt reversals.
Quat quaternion(const Matrix& m) {
    Vec a = m.right, b = m.up, c = m.at;
    float tr = a.x + b.y + c.z;
    if (tr > 0) {
        float s = 2 * std::sqrt(1 + tr);
        return {{(b.z - c.y) / s, (c.x - a.z) / s, (a.y - b.x) / s}, s * .25f};
    }
    if (a.x > b.y && a.x > c.z) {
        float s = 2 * std::sqrt(1 + a.x - b.y - c.z);
        return {{s * .25f, (b.x + a.y) / s, (c.x + a.z) / s}, (b.z - c.y) / s};
    }
    if (b.y > c.z) {
        float s = 2 * std::sqrt(1 + b.y - a.x - c.z);
        return {{(b.x + a.y) / s, s * .25f, (c.y + b.z) / s}, (c.x - a.z) / s};
    }
    float s = 2 * std::sqrt(1 + c.z - a.x - b.y);
    return {{(c.x + a.z) / s, (c.y + b.z) / s, s * .25f}, (a.y - b.x) / s};
}
Matrix mixLocal(const Matrix& a, Matrix b, float t) {
    if (t >= 1)
        return b;
    // Normalise the source even at t=0. Inverting approximate RW bases
    // by transpose and recomposing a long chain otherwise amplifies their
    // scale error, rejecting the first frame of a walk -> C01 stop.
    Quat x = quaternion(a), y = quaternion(b);
    float u = (x.v.dot(y.v) + x.w * y.w < 0 ? -t : t);
    Quat q{x.v * (1 - t) + y.v * u, x.w * (1 - t) + y.w * u};
    float r = 1 / std::sqrt(q.v.length2() + q.w * q.w);
    q.v = q.v * r;
    q.w *= r;
    b.right = q.transform({1, 0, 0});
    b.up = q.transform({0, 1, 0});
    b.at = q.transform({0, 0, 1});
    b.pos = a.pos * (1 - t) + b.pos * t;
    return b;
}
void turn(Matrix& m, Vec origin, Vec axis, float angle) {
    if (std::abs(angle) < 1.e-6f)
        return;
    m.right = rotate(m.right, axis, angle);
    m.up = rotate(m.up, axis, angle);
    m.at = rotate(m.at, axis, angle);
    m.pos = origin + rotate(m.pos - origin, axis, angle);
}
} // namespace

void Motion::blendPose(Matrix* pose, const Rig& rig, float dt, float duration, bool changed) {
    if (changed) {
        std::copy_n(history, rig.count, source);
        age = 0;
        blendDuration = duration;
    }
    blend = blendDuration > 0 ? ease(age / blendDuration) : 1;
    if (blend < 1) {
        // Parent-local rotation blend + forward kinematics: the hand doesn't
        // shrink towards the shoulder and a bent knee keeps its segment lengths.
        for (int i = rig.count - 1; i > 0; --i)
            pose[i] = relative(pose[rig.parent[i]], pose[i]);
        for (int i = 0; i < rig.count; ++i) {
            pose[i] = mixLocal(source[i], pose[i], blend);
            history[i] = pose[i];
            if (i)
                pose[i] = compose(pose[rig.parent[i]], pose[i]);
        }
        age += dt;
    } else {
        history[0] = pose[0];
        for (int i = 1; i < rig.count; ++i)
            history[i] = relative(pose[rig.parent[i]], pose[i]);
    }
}

bool Motion::process(Matrix* pose, const Rig& rig, const Matrix& root, int clip, float dt,
                     const Options& opt, const Ground& ground) {
    if (!pose || !rigid(root) || root.up.y < .96f || clip < 1 || clip > 3 || rig.count < 1 ||
        rig.count > capacity || rig.spine < 0 || rig.spine >= rig.count) {
        reset();
        return false;
    }
    for (int i = 0; i < rig.count; ++i)
        if (!rigid(pose[i]) || (i && (rig.parent[i] < 0 || rig.parent[i] >= i))) {
            reset();
            return false;
        }
    Vec direction = unit({root.at.x, 0, root.at.z}, {0, 0, 1});
    Vec step = root.pos - lastRoot;
    // A render stall need not imply a teleport: when the controller has
    // barely moved on a known tread, continue from the same planted foot.
    if (feet.onTreads() && dt >= .18f && dt < 2.f && step.length2() < 9.f &&
        direction.dot(lastDirection) > .99f && clip <= 2)
        dt = 1.f / 60;
    bool fresh = !action || !(dt > .00005f && dt < .18f) || step.length2() > 32.f * 32.f;
    if (fresh) {
        feet = {};
        yawOffset = speed = turnRate = age = blendDuration = twist = lean = bank = 0;
        lastDirection = direction;
        step = {};
        dt = 1.f / 60;
    }
    // The original tank controls request walk even when A/D only change yaw.
    // A full forward stride here makes the feet sweep across several treads.
    // Use a clean neutral base from this actor, not a previously solved pose.
    float delta = std::atan2(lastDirection.cross(direction).y, lastDirection.dot(direction));
    float instantaneous = std::min(300.f, Vec{step.x, 0, step.z}.length() / dt);
    if (clip == 1) {
        std::copy_n(pose, rig.count, rest);
        haveRest = true;
    }
    bool pivot = clip == 2 && haveRest && opt.turnTime > 0 && opt.ik > 0 && instantaneous < 1.f &&
                 (std::abs(delta) > .0008f || pivoting());
    if (pivot)
        std::copy_n(rest, rig.count, pose);
    Attachments outfit;
    outfit.capture(rig, pose);
    int state = pivot ? pivotAction : clip;
    bool moving = clip != 1 && !pivot;
    float duration = opt.blendTime * (moving ? (action == 1 ? opt.start : opt.change) : opt.stop);
    blendPose(pose, rig, dt, duration, !fresh && action != state);
    action = state;
    lastRoot = root.pos;

    // Counter the new gameplay yaw in model space, then release the offset
    // on the short arc. The movement vector and the collision root are intact.
    lastDirection = direction;
    float oldOffset = yawOffset;
    float error = std::remainder(delta - yawOffset, 6.283185307f);
    if (std::abs(error) > 3.135f && std::abs(turnRate) > .2f)
        error = std::copysign(std::abs(error), turnRate);
    float follow = opt.turnTime > 0 ? 1 - std::exp(-dt * 2.6f / opt.turnTime) : 1.f;
    float limit = (moving ? 15.f : 10.f) * dt;
    float advance = opt.turnTime > 0 ? std::clamp(error * follow, -limit, limit) : error;
    yawOffset = advance - error;
    if (std::abs(yawOffset) < .0001f)
        yawOffset = 0;
    turnRate = opt.turnTime > 0 ? std::remainder(delta + yawOffset - oldOffset, 6.283185307f) / dt : 0;
    facing = rotate(direction, vertical, yawOffset);
    speed = approach(speed, instantaneous, dt, 13);
    // Chest leads the hips; acceleration and braking have opposite leans.
    // No tilt around the clump origin, which would pull the feet off the floor.
    float drive = std::clamp((instantaneous - speed) / 95.f, -1.f, 1.f);
    twist = approach(twist, std::clamp(-.38f * yawOffset + .018f * turnRate, -.39f, .39f), dt, 21);
    lean = approach(lean, .079f * drive, dt, 18);
    bank = approach(bank, -std::clamp(turnRate * .024f, -.13f, .13f) * saturate(speed / 90), dt, 12);
    Vec chest = pose[rig.spine].pos;
    for (int i = 0; i < rig.count; ++i) {
        auto& m = pose[i];
        if (opt.body > 0 && rig.below(i, rig.spine)) {
            turn(m, chest, vertical, twist * opt.body);
            turn(m, chest, {1, 0, 0}, lean * opt.body);
            turn(m, chest, {0, 0, 1}, bank * opt.body);
        }
        turn(m, {}, vertical, yawOffset);
        m = compose(root, m);
    }
    feet.apply(pose, rig, root.pos, facing, dt, speed, turnRate, opt.ik,
               moving, ground, moving && clip == 2);
    outfit.restore(rig, pose, feet.onTreads() && opt.ik >= .999f);
    for (int i = 0; i < rig.count; ++i) {
        pose[i] = relative(root, pose[i]);
        pose[i].flags &= ~0x20000u;
        if (!rigid(pose[i])) {
            reset();
            return false;
        }
    }
    return true;
}
} // namespace pal4::locomotor
