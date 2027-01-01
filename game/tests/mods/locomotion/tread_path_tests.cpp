// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "tread_path.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace {
using namespace pal4::locomotor;
#ifdef _MSC_VER
#define parseRow sscanf_s
#else
#define parseRow std::sscanf
#endif
void check(bool v, int line) {
    if (!v) {
        std::fprintf(stderr, "Tread path assertion at %d\n", line);
        std::exit(1);
    }
}
#define CHECK(expr) check(bool(expr), __LINE__)
constexpr Vec east{1, 0, 0};

struct Profile {
    struct Row {
        float x, z, nav, height;
        Vec n;
    };
    std::vector<Row> rows;
    int calls{};
    explicit Profile(const char* name) {
        auto dir = std::getenv("PAL4_TEST_PROFILE_ROOT") ? std::filesystem::path(std::getenv("PAL4_TEST_PROFILE_ROOT")) : std::filesystem::path(__FILE__).parent_path();
        std::ifstream file(dir / "terrain" / name);
        std::string line;
        CHECK(std::getline(file, line));
        while (std::getline(file, line)) {
            Row r{};
            CHECK(parseRow(line.c_str(), "%f,%f,%f,%f,%f,%f,%f", &r.x, &r.z, &r.nav, &r.height, &r.n.x,
                           &r.n.y, &r.n.z) == 7);
            rows.push_back(r);
        }
        CHECK(rows.size() == 641);
    }
    static bool sample(void* ctx, Vec p, float& y, Vec& normal) {
        auto& profile = *static_cast<Profile*>(ctx);
        ++profile.calls;
        int i = static_cast<int>(std::round(4 * (p.x - profile.rows[0].x)));
        if (i < 0 || i >= static_cast<int>(profile.rows.size()))
            return false;
        const Row& r = profile.rows[i];
        normal = r.n;
        y = r.height;
        return std::abs(p.y - y) <= 18;
    }
    void verify(bool stairs) {
        int total = 0, peak = 0, active = 0;
        Ground ground{this, nullptr, sample};
        for (int sign : {-1, 1}) {
            for (auto& r : rows) {
                Vec root{r.x, r.nav, r.z};
                TreadPath p;
                calls = 0;
                bool detected = planTreads(p, root, east * float(sign), 32, ground);
                CHECK(calls <= 45);
                total += calls;
                peak = std::max(peak, calls);
                if (!stairs) {
                    CHECK(!detected && !p.count);
                    continue;
                }
                CHECK(detected);
                ++active;
                CHECK(p.direction == sign && p.count >= 3 && p.count <= 7);
                CHECK(p.steps[p.current].begin <= 0 && p.steps[p.current].end >= 0);
                CHECK(std::abs(p.steps[p.current].height - r.height) < .01f);
                if (r.x >= -1752 && r.x <= -1647) {
                    if (p.current < 2 || p.current + 2 >= p.count)
                        std::fprintf(stderr, "x %.3f sign %d index %d/%d\n", r.x, sign, p.current, p.count);
                    CHECK(p.current >= 2 && p.current + 2 < p.count);
                }
                for (int i = 0; i < p.count; ++i) {
                    auto& t = p.steps[i];
                    float y{};
                    Vec n{};
                    CHECK(t.begin < t.end && t.center.y == t.height);
                    if (!sample(this, t.center, y, n) || std::abs(y - t.height) >= .01f) {
                        std::fprintf(
                            stderr,
                            "x %.3f heading %d index %d/%d center %.3f (%.3f..%.3f) y %.3f vs %.3f\n", r.x,
                            sign, i, p.count, t.center.x, t.begin, t.end, y, t.height);
                        CHECK(false);
                    }
                    CHECK(std::abs((t.center.x - r.x) * sign - (t.begin + t.end) * .5f) < .001f);
                    if (i > 0) {
                        auto& prev = p.steps[i - 1];
                        CHECK(prev.end == t.begin);
                        CHECK(std::abs((t.height - prev.height) * sign - 5.96f) < .1f);
                        for (int side : {-1, 1}) {
                            Vec edge = root + east * (sign * (t.begin + .14f * side));
                            edge.y = t.height;
                            CHECK(sample(this, edge, y, n));
                            CHECK(std::abs(y - (side > 0 ? t.height : prev.height)) < .01f);
                        }
                    }
                }
            }
        }
        std::printf("%s: %d/1282 detections, %.1f probes mean, %d peak\n", stairs ? "Q10" : "Q01", active,
                    total / 1282., peak);
    }
    void verifyBoat() {
        Ground ground{this, nullptr, sample};
        int paths = 0, peak = 0;
        for (int sign : {-1, 1}) {
            for (const Row& r : rows) {
                if (r.x < 101 || r.x > 171)
                    continue;
                for (float len = 33; len <= 40; len += .25f) {
                    TreadPath p;
                    calls = 0;
                    bool ok = planTreads(p, {r.x, r.nav, r.z}, east * float(sign), len, ground);
                    if (!ok)
                        std::fprintf(stderr, "boat x=%.2f dir=%d length=%.2f\n", r.x, sign, len);
                    CHECK(ok && p.count >= 3 && p.direction == sign);
                    ++paths;
                    peak = std::max(peak, calls);
                    const auto& t = p.steps[p.current];
                    CHECK(t.begin <= 0 && t.end >= 0);
                    CHECK(std::abs(t.height - r.height) <= 1.16f);
                    if (r.x >= 110.5f && r.x <= 165.5f)
                        CHECK(p.current > 0 && p.current + 1 < p.count);
                    for (int i = 0; i < p.count; ++i) {
                        auto& s = p.steps[i];
                        if (i > 0) {
                            const auto& last = p.steps[i - 1];
                            CHECK(last.end == s.begin && (s.height - last.height) * sign > 4);
                        }
                        for (float dx : {-3.15f, 0.f, 3.15f}) {
                            float y{};
                            Vec n{};
                            CHECK(sample(this, s.center + east * dx, y, n));
                            if (std::abs(y - s.height) > .12f)
                                std::fprintf(stderr,
                                             "boat x=%.2f dir=%d length=%.2f step=%d/%d center=%.3f "
                                             "dx=%.2f ref=%.2f y=%.2f\n",
                                             r.x, sign, len, i, p.count, s.center.x, dx, s.height, y);
                            CHECK(std::abs(y - s.height) < .12f);
                        }
                    }
                }
            }
        }
        std::printf("CN11: %d paths, all sole probes clear, %d peak queries\n", paths, peak);
    }
};

struct Model {
    enum Shape { Flight, Flat, Ramp, Curb, Pit, BadHeight, Missing, BadNormal, Wall, FakeRamp } shape{};
    int calls{};
    static bool sample(void* ctx, Vec p, float& y, Vec& n) {
        ++static_cast<Model*>(ctx)->calls;
        n = {0, 1, 0};
        y = 0;
        constexpr float nan = std::numeric_limits<float>::quiet_NaN();
        switch (static_cast<Model*>(ctx)->shape) {
        case Flight:
            y = 5 * std::clamp(1 + std::floor(p.x / 10), 0.f, 9.f);
            break;
        case Flat:
            break;
        case Ramp:
            n = unit({-.5f, 1, 0}, {});
            y = p.x * .5f;
            break;
        case FakeRamp:
            y = p.x * .5f;
            break;
        case Curb:
            y = p.x > 0 ? 5.f : 0;
            break;
        case Pit:
            y = std::abs(p.x) < 6 ? -5.f : 0;
            break;
        case BadHeight:
            y = nan;
            break;
        case Missing:
            return false;
        case BadNormal:
            n = {0, nan, 0};
            break;
        case Wall:
            y = 14.f * std::floor(p.x / 10);
            break;
        }
        return std::abs(p.y - y) <= 18;
    }
};
} // namespace

int main() {
    Profile("stairs.csv").verify(true);
    Profile("slope.csv").verify(false);
    Profile("boat.csv").verifyBoat();
    TreadPath p;
    Model m;
    const Ground g{&m, nullptr, Model::sample};
    for (int sign : {-1, 1}) {
        for (Vec heading : {east, Vec{1, .2f, 1}}) {
            CHECK(planTreads(p, {34, 20, 0}, heading * float(sign), 32, g));
            CHECK(p.direction == sign && p.current >= 2 && p.current + 2 < p.count);
            CHECK(std::abs(p.steps[p.current].center.x - 35) < .12f);
            CHECK(std::abs(p.steps[p.current + 1].center.x - (35 + 10 * sign)) < .12f);
            CHECK(planTreads(p, {86, 45, 0}, heading * float(sign), 32, g));
            CHECK(p.steps[p.current].height == 45 && std::abs(p.steps[p.current].center.x - 85) < .2f);
            CHECK(planTreads(p, {-6, 0, 0}, heading * float(sign), 32, g));
            CHECK(p.steps[p.current].height == 0 && std::abs(p.steps[p.current].center.x + 5) < .2f);
        }
    }
    CHECK(!planTreads(p, {34, 20, 0}, {}, 32, g));
    CHECK(!planTreads(p, {34, 20, 0}, east, 32, {}));
    for (auto shape : {Model::Flat, Model::Ramp, Model::FakeRamp, Model::Curb, Model::Pit, Model::BadHeight,
                       Model::Missing, Model::BadNormal, Model::Wall}) {
        m.shape = shape;
        m.calls = 0;
        CHECK(!planTreads(p, {}, east, 32, g) && p.count == 0);
        if (shape == Model::Flat)
            CHECK(m.calls == 3);
    }
}
