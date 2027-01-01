// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "motion.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace pal4::locomotor;

namespace {
void check(bool value, int line) {
    if (!value) {
        std::fprintf(stderr, "Motion assertion at %d\n", line);
        std::exit(1);
    }
}
#define CHECK(x) check(bool(x), __LINE__)
constexpr float rad = .01745329252f;
Matrix root(float degrees) {
    Matrix m;
    m.right = rotate(m.right, {0, 1, 0}, degrees * rad);
    m.at = rotate(m.at, {0, 1, 0}, degrees * rad);
    return m;
}
struct Test {
    Motion motion;
    Options opt{.18f, .14f, 0, 0};
    Rig rig{};
    Matrix pose[3]{};
    Test() {
        rig.count = 3;
        rig.spine = 1;
        rig.parent[0] = -1;
        rig.parent[1] = 0;
        rig.parent[2] = 1;
    }
    void frame(int clip, float angle, float yaw, float dt = 1.f / 60, float z = 0) {
        Matrix r = root(yaw);
        r.pos = {7, -21, z};
        pose[0] = {};
        pose[1] = root(angle);
        pose[1].pos = {0, 5, 0};
        pose[2] = pose[1];
        pose[2].pos = pose[1].point({0, 0, 15});
        CHECK(motion.process(pose, rig, r, clip, dt, opt, {}));
        CHECK(std::abs((pose[2].pos - pose[1].pos).length() - 15) < .001f);
        for (auto& p : pose)
            CHECK(rigid(p));
    }
};
} // namespace
int main() {
    // A native C02 palette can be within the RW tolerance but not
    // orthonormal. Rebuilding parent-local matrices unnormalised at t=0
    // amplifies that error and rejects the entire first C01 frame.
    Test stop;
    for (auto& m : stop.pose)
        m.right.x = 1.003f;
    CHECK(stop.motion.process(stop.pose, stop.rig, {}, 2, .016f, stop.opt, {}));
    for (auto& m : stop.pose)
        m = {};
    CHECK(stop.motion.process(stop.pose, stop.rig, {}, 1, .016f, stop.opt, {}));
    CHECK(stop.motion.blend == 0 && rigid(stop.pose[2]));
    Test t;
    t.frame(1, 0, 0);
    t.frame(2, 180, 0);
    CHECK(t.motion.blend == 0 && t.pose[2].pos.z > 14.99f);
    for (int i = 0; i < 5; ++i)
        t.frame(2, 180, 0);
    CHECK(t.motion.blend > .25f && t.motion.blend < .9f);
    Vec before = t.pose[2].pos;
    t.frame(3, -75, 0);
    CHECK((before - t.pose[2].pos).length() < .001f);
    for (int i = 0; i < 18; ++i)
        t.frame(3, -75, 0);
    CHECK(t.motion.blend == 1 && t.pose[2].pos.x < -14);
    t.frame(3, -75, 178);
    CHECK(std::abs(t.motion.turnRate) <= 15.01f && std::abs(t.motion.yawOffset) > 2.5f);
    for (int i = 0; i < 34; ++i)
        t.frame(3, -75, 178);
    CHECK(std::abs(t.motion.yawOffset) < .002f);
    t.frame(3, -75, -178);
    CHECK(t.motion.turnRate > 0 && t.motion.turnRate < 4.f && std::abs(t.motion.yawOffset) < .08f);
    t.frame(2, 0, 0, .016f, 62);
    CHECK(t.motion.blend == 1 && t.motion.yawOffset == 0 && t.motion.speed == 0);
    t.frame(1, 15, 0, .25f);
    CHECK(t.motion.blend == 1);
    t.opt.body = 1;
    for (int i = 0; i < 4; ++i)
        t.frame(2, 0, 8.f * i, 1.f / 60, 2.f * i);
    CHECK(t.motion.lean > 0 && t.motion.twist > 0 && t.motion.bank < 0);
    for (int i = 0; i < 4; ++i)
        t.frame(1, 0, 24, 1.f / 60, 6);
    CHECK(t.motion.lean < 0);
    t.pose[2].pos.y = std::numeric_limits<float>::infinity();
    CHECK(!t.motion.process(t.pose, t.rig, {}, 1, .016f, t.opt, {}));
    t.frame(2, 0, 0);
    CHECK(t.motion.blend == 1);
    CHECK(!t.motion.process(t.pose, t.rig, {}, 4, .016f, t.opt, {}));
    // The RW client reports a walking clip while A/D turn in place.
    t.opt.ik = 1;
    t.frame(1, 0, 0);
    for (int i = 1; i <= 24; ++i) {
        t.frame(2, 130, 2.f * i);
        CHECK(t.motion.pivoting());
        CHECK(t.pose[2].pos.z > 14);
    }
    t.frame(2, 130, 50, 1.f / 60, 1.2f);
    CHECK(!t.motion.pivoting() && t.motion.blend == 0);
    t.motion.reset();
    t.frame(2, 130, 12);
    CHECK(!t.motion.pivoting() && t.pose[2].pos.z < 0);
    std::puts("OK: interrupted blends, segment length, braking, pivot, wrap, reset, invalid pose and clip");
}
