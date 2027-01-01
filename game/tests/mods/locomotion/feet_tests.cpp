// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "feet.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace pal4::locomotor;
void check(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "Feet test failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(test) check((test), __LINE__)
bool near(float a, float b) { return std::abs(a - b) < .002f; }
bool near(Vec a, Vec b) { return (a - b).length() < .002f; }

struct Clip {
    Rig rig{};
    Matrix m[13]{};
    Clip() {
        rig.count = 13;
        rig.pelvis = 0;
        rig.spine = 1;
        rig.parent[0] = -1;
        m[0].pos = {0, 34, 0};
        m[1].pos = {0, 39, 0};
        for (int i = 0; i < 2; ++i) {
            int j = 2 + i * 5;
            float x = i ? 3.f : -3.f;
            rig.legs[i] = {j, j + 1, j + 2, j + 3, {4, -1.5f, 0}, {4, 4, 0}};
            rig.parent[j] = 1;
            for (int k = j + 1; k <= j + 4; ++k)
                rig.parent[k] = k - 1;
            m[j].pos = {x, 34, 0};
            m[j + 1].pos = {x, 19, 4};
            // PAL4-like local axes: +X down, +Y forward.
            m[j + 2] = {{0, -1, 0}, 17, {0, 0, 1}, 21, {-1, 0, 0}, 22, {x, 4, 0}, 23};
            m[j + 3].pos = {x, 1, 3};
            m[j + 4].pos = {x, 1, 5};
        }
        rig.parent[12] = 2; // unrelated branch, must not turn with the knee
        m[12].pos = {-4, 20, 1};
    }
    Vec sole(int i) const {
        auto& l = rig.legs[i];
        return m[l.foot].point((l.heelLocal + l.ballLocal) * .5f);
    }
    void inspect(const Clip& src) const {
        for (int j = 0; j < rig.count; ++j) {
            const Matrix& a = m[j];
            const Matrix& b = src.m[j];
            CHECK(a.flags == b.flags && a.pad1 == b.pad1 && a.pad2 == b.pad2 && a.pad3 == b.pad3);
            CHECK(near(a.right.cross(a.up), a.at));
            CHECK(near(a.up.length(), 1) && near(a.right.length(), 1));
        }
        for (const auto& l : rig.legs) {
            for (int j = l.thigh; j < l.toe + 1; ++j) {
                Vec before = src.m[j].inverseVector(src.m[j + 1].pos - src.m[j].pos);
                CHECK(near(m[j].point(before), m[j + 1].pos));
            }
        }
        CHECK(near(m[12].pos - m[0].pos, src.m[12].pos - src.m[0].pos));
        CHECK(near(m[12].up, src.m[12].up));
    }
};

struct Surface {
    float x{}, z{}, step{}, offset{};
    bool edge{};
    float height(Vec p) const { return x * p.x + z * p.z + offset + ((edge ? p.z : p.x) > 0 ? step : 0); }
    static bool sample(void* ctx, Vec p, float& y) {
        y = static_cast<Surface*>(ctx)->height(p);
        return true;
    }
    static bool surface(void* ctx, Vec p, float& y, Vec& n) {
        auto& s = *static_cast<Surface*>(ctx);
        n = unit({-s.x, 1, -s.z}, {});
        return sample(ctx, p, y);
    }
    Ground probes(bool normals = true) { return {this, sample, normals ? surface : nullptr}; }
};

Clip apply(Feet& f, Clip src, Ground g, float speed = 0, float turn = 0, float w = 1, float dt = 1.f / 60) {
    Clip dst = src;
    f.apply(dst.m, dst.rig, {}, {0, 0, 1}, dt, speed, turn, w, speed > 0, g);
    dst.inspect(src);
    return dst;
}
void groundTests() {
    Clip src;
    for (bool normals : {true, false}) {
        for (float rise : {-5.961f, -4.f, 4.f, 5.961f}) {
            Feet f;
            Surface s{0, 0, rise};
            Clip dst = apply(f, src, s.probes(normals));
            CHECK(near(dst.sole(0).y, 0) && near(dst.sole(1).y, rise));
            CHECK(f.pelvisShift * rise > 0 && near(f.residual[1], 0));
            CHECK(dst.m[3].pos.z > 0 && dst.m[8].pos.z > 0);
            s.edge = true;
            f = {};
            dst = apply(f, src, s.probes(normals));
            CHECK(near(dst.sole(0).y, std::max(rise, 0.f)) && near(f.tilt[0], 0));
        }
        Feet f;
        Surface slope{.268428f / .939912f, -.210977f / .939912f};
        Clip dst = apply(f, src, slope.probes(normals));
        CHECK(f.tilt[0] > .29f && f.tilt[1] > .29f);
        for (const auto& l : src.rig.legs)
            for (Vec p : {l.heelLocal, l.ballLocal}) {
                Vec v = dst.m[l.foot].point(p);
                CHECK(near(slope.height(v), v.y));
            }
    }
}
void phaseTests() {
    Feet f;
    Surface s;
    Clip src;
    apply(f, src, s.probes(), 50);
    for (int i = 4; i <= 6; ++i)
        src.m[i].pos.z += .25f;
    Clip dst = apply(f, src, s.probes(), 50);
    CHECK(near(f.lock[0], 1) && near(dst.sole(0).z, 1.25f));
    // Low-clearance walk: a shoe moving forward relative to the root must
    // already be free even before reaching its (small) maximum height.
    for (int i = 9; i <= 11; ++i)
        src.m[i].pos = src.m[i].pos + Vec{0, 1.4f, .9f};
    dst = apply(f, src, s.probes(), 50);
    CHECK(f.contact[1] == 0 && f.lock[1] == 0 && near(dst.sole(1), src.sole(1)));
    for (int i = 9; i <= 11; ++i)
        src.m[i].pos = src.m[i].pos - Vec{0, 1.4f, .9f};
    for (int i = 4; i <= 6; ++i)
        src.m[i].pos.y += 4;
    dst = apply(f, src, s.probes(), 50);
    CHECK(f.contact[0] == 0 && f.lock[0] == 0 && near(dst.sole(0), src.sole(0)));
    s = {0, 0, -6, 6};
    dst = apply(f, src, s.probes(), 50);
    CHECK(near(dst.sole(0).y, 6) && near(dst.sole(1).y, 0));
    s = {};
    f = {};
    src = {};
    for (int frame = 0; frame < 40; ++frame) {
        dst = apply(f, src, s.probes(), 0, 2.5f);
        CHECK(f.lock[0] == 0 && f.lock[1] == 0);
        CHECK(f.stepLift[0] == 0 || f.stepLift[1] == 0);
        if (frame == 6)
            CHECK(f.stepLift[1] > 1 && f.sway < -.3f && dst.sole(1).y > 1);
        if (frame == 19)
            CHECK(f.stepLift[0] > 1 && f.sway > .3f && dst.sole(0).y > 1);
    }
    for (int i = 0; i < 18; ++i)
        dst = apply(f, src, s.probes());
    CHECK(near(f.sway, 0) && near(dst.sole(0).y, 0) && near(dst.sole(1).y, 0));
    f = {};
    for (int i = 0; i < 7; ++i)
        dst = apply(f, src, s.probes(), 0, -2.5f);
    CHECK(f.stepLift[0] > 1 && f.sway > .3f);
    // Original PAL4 clumps place the left hip on +X.
    for (auto& m : src.m)
        m.pos.x = -m.pos.x;
    f = {};
    for (int i = 0; i < 7; ++i)
        dst = apply(f, src, s.probes(), 0, 2.5f);
    CHECK(f.stepLift[0] > 1 && f.sway > .3f && dst.m[0].pos.x < -.3f);
}
void robustnessTests() {
    Surface step{0, 0, -4};
    Feet f;
    Clip src;
    apply(f, src, step.probes());
    Clip dst = apply(f, src, step.probes(), 0, 0, 0);
    CHECK(std::memcmp(src.m, dst.m, sizeof(src.m)) == 0);
    step.offset = 50;
    dst = apply(f, src, step.probes());
    CHECK(std::memcmp(src.m, dst.m, sizeof(src.m)) == 0);
    step = {};
    dst = apply(f, src, step.probes());
    CHECK(std::memcmp(src.m, dst.m, sizeof(src.m)) == 0);
    src.m[3].pos.z = 0; // singular knee at full extension
    // Cross the neutral pelvis height in one frame: even though the ankle
    // is already on target, the reach limit must still protect the knee.
    f.pelvisShift = 30 * .013f * (std::exp(37.f / 60) - 1);
    dst = apply(f, src, step.probes());
    CHECK(near(f.pelvisShift, 0) && dst.m[3].pos.z > 1);
    // Each segment passes the absolute length check, but 0.5% of the chain
    // exceeds the entire range between folded and extended. Bounds must not
    // invert, and the segment lengths must survive the solve.
    Clip skew = src;
    skew.m[2].pos.y = 125;
    skew.m[3].pos.y = 124.875f;
    Feet malformed{};
    dst = apply(malformed, skew, step.probes());
    CHECK(dst.m[3].pos.valid() && dst.m[4].pos.valid());
    for (int i = 0; i < 180; ++i) {
        step.x = .22f * std::sin(i * .21f);
        step.z = .27f * std::cos(i * .13f);
        dst = apply(f, src, step.probes(), 0, 0, 1, (i % 2 ? 1.f / 30 : 1.f / 120));
        CHECK(dst.m[3].pos.z >= (dst.m[2].pos.z + dst.m[4].pos.z) * .5f - .01f);
    }
}
void slopePivotTests() {
    // Q01 slope at (-3475, -469). Start almost straight, alternating the
    // sign of a tiny animated knee offset to exercise the singularity.
    const Vec root{-3475, -435.59f, -469}, up{0, 1, 0};
    Surface s{.268428f / .939912f, -.210977f / .939912f};
    s.offset = -436.10541f - s.height(root);
    constexpr float dt = 1.f / 60;
    Feet f{};
    float lastBend[2]{}, lastPelvis = 0;
    Vec lastSole[2]{};
    for (int frame = 0; frame < 150; ++frame) {
        // Hold, turn by 75.6 degrees, pause, turn back, settle.
        int step = std::clamp(frame - 28, 0, 35) - std::clamp(frame - 86, 0, 35);
        int dir = (frame >= 29 && frame < 64) ? 1 : (frame >= 87 && frame < 122 ? -1 : 0);
        float yaw = (90 + 2.16f * step) * .017453293f;
        Vec forward = rotate({0, 0, 1}, up, yaw);
        Clip src;
        src.m[3].pos.z = src.m[8].pos.z = frame % 2 ? -.02f : .02f;
        for (auto& m : src.m) {
            m.pos.x = -m.pos.x; // left hip on +X in the original clumps
            m.pos = root + rotate(m.pos, up, yaw);
            m.right = rotate(m.right, up, yaw);
            m.up = rotate(m.up, up, yaw);
            m.at = rotate(m.at, up, yaw);
        }
        Clip dst = src;
        f.apply(dst.m, dst.rig, root, forward, dt, 0, dir * 2.16f * .017453293f / dt, 1, false, s.probes());
        dst.inspect(src);
        if (frame)
            CHECK(std::abs(f.pelvisShift - lastPelvis) < .30f);
        lastPelvis = f.pelvisShift;
        for (int i = 0; i < 2; ++i) {
            const Leg& leg = dst.rig.legs[i];
            Vec thigh = dst.m[leg.calf].pos - dst.m[leg.thigh].pos;
            Vec shin = dst.m[leg.foot].pos - dst.m[leg.calf].pos;
            Vec axis = unit(thigh + shin, -up);
            float bend = std::atan2(thigh.cross(shin).length(), thigh.dot(shin)) * 57.29578f;
            CHECK(bend > 10);
            CHECK((thigh - axis * thigh.dot(axis)).dot(forward) > 1);
            CHECK(std::abs(dst.sole(i).y - s.height(dst.sole(i)) - f.stepLift[i]) < .25f);
            if (frame) {
                CHECK(std::abs(bend - lastBend[i]) < 9);
                if (f.contact[i] > .98f)
                    CHECK((dst.sole(i) - lastSole[i]).length() < .8f);
            }
            lastBend[i] = bend;
            lastSole[i] = dst.sole(i);
        }
    }
}
void walkingStepTests() {
    // A near-extended C02 on two different treads. The lower leg needs
    // flex reserve even while the animated ankle is leaving support.
    Surface surface{0, 0, 5.961f};
    Feet walk{};
    for (int frame = 0; frame < 28; ++frame) {
        Vec root{0, 2.9f, frame * (68.f / 60)};
        Clip src;
        src.m[3].pos.z = src.m[8].pos.z = .001f;
        for (auto& m : src.m)
            m.pos = m.pos + root;
        Clip dst = src;
        walk.apply(dst.m, dst.rig, root, {0, 0, 1}, 1.f / 60, 68, 0, 1, true, surface.probes(), true);
        dst.inspect(src);
        if (frame > 0) {
            Vec thigh = dst.m[3].pos - dst.m[2].pos, shin = dst.m[4].pos - dst.m[3].pos;
            float flex = std::atan2(thigh.cross(shin).length(), thigh.dot(shin)) * 57.29578f;
            CHECK(flex >= 8.f);
            CHECK(std::abs(dst.sole(0).y) < .3f);
            CHECK(std::abs(dst.sole(1).y - surface.step) < .3f);
        }
    }
}
void transitionTests() {
    // A navigation ramp can run several units above the visible tread.
    Surface s;
    Clip src;
    Feet f;
    apply(f, src, s.probes());
    s.offset = -5;
    s.step = 5.961f;
    Clip dst = apply(f, src, s.probes());
    CHECK(dst.sole(1).y >= .959f && dst.sole(0).y > -5);
    for (int i = 0; i < 35; ++i)
        dst = apply(f, src, s.probes());
    CHECK(near(dst.sole(1).y, .961f) && near(dst.sole(0).y, -5));
    // A missing world or a new scene must not reuse the last world's anchors.
    dst = apply(f, src, {});
    CHECK(std::memcmp(src.m, dst.m, sizeof(src.m)) == 0);
    CHECK(f.lock[0] == 0 && f.pelvisShift == 0);
    s = {};
    apply(f, src, s.probes());
    for (auto& m : src.m)
        m.pos = m.pos + Vec{2000, 100, -1500};
    s.offset = 100;
    dst = src;
    f.apply(dst.m, dst.rig, {2000, 100, -1500}, {0, 0, 1}, 1.f / 60, 0, 0, 1, false, s.probes());
    CHECK(f.lock[0] == 1 && near(dst.sole(0), src.sole(0)));
    // A moving reversal should not introduce the stationary pivot gesture.
    for (int frame = 0; frame < 5; ++frame) {
        dst = src;
        f.apply(dst.m, dst.rig, {2000, 100, -1500}, {0, 0, -1}, 1.f / 60, 80, 5, 1, true, s.probes());
        CHECK(f.lock[0] == 0 && f.stepLift[0] == 0 && f.stepLift[1] == 0);
    }
}
} // namespace

int main() {
    groundTests();
    phaseTests();
    robustnessTests();
    slopePivotTests();
    walkingStepTests();
    transitionTests();
}
