// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#include "stairs.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using namespace pal4::locomotor;
#ifdef _MSC_VER
#define parseRow sscanf_s
#else
#define parseRow std::sscanf
#endif

namespace {
void check(bool value, int line) {
    if (!value) {
        std::fprintf(stderr, "Stairs assertion at %d\n", line);
        std::exit(1);
    }
}
#define CHECK(expr) check(bool(expr), __LINE__)
constexpr Vec east{1, 0, 0}, west{-1, 0, 0};
constexpr float nanValue = std::numeric_limits<float>::quiet_NaN();

struct Row {
    float x, z, nav, height;
    Vec normal;
};
struct Profile {
    std::vector<Row> rows;
    int calls{};
    explicit Profile(const char* name) {
        auto root = std::getenv("PAL4_TEST_PROFILE_ROOT") ? std::filesystem::path(std::getenv("PAL4_TEST_PROFILE_ROOT")) : std::filesystem::path(__FILE__).parent_path();
        std::ifstream f(root / "terrain" / name);
        std::string line;
        CHECK(std::getline(f, line) && line == "x,z,nav,y,nx,ny,nz");
        while (std::getline(f, line)) {
            Row r{};
            CHECK(parseRow(line.c_str(), "%f,%f,%f,%f,%f,%f,%f", &r.x, &r.z, &r.nav, &r.height, &r.normal.x,
                           &r.normal.y, &r.normal.z) == 7);
            rows.push_back(r);
        }
        CHECK(rows.size() == 641);
    }
    static bool surface(void* context, Vec p, float& y, Vec& normal) {
        auto& self = *static_cast<Profile*>(context);
        ++self.calls;
        const int i = static_cast<int>(std::round((p.x - self.rows.front().x) * 4));
        if (i < 0 || i >= static_cast<int>(self.rows.size()))
            return false; // do not invent terrain outside the actual profile
        auto& r = self.rows[i];
        y = r.height;
        normal = r.normal;
        return true;
    }
    void verify(bool stair) {
        const Ground ground{this, nullptr, surface};
        for (int sign : {1, -1}) {
            Stairs state;
            const Vec heading = east * float(sign);
            for (int i = 0; i < 641; ++i) {
                auto& r = rows[sign > 0 ? i : 640 - i];
                const Vec p{r.x, r.nav, r.z};
                calls = 0;
                const bool walk = state.update(p, heading, ground);
                CHECK(calls <= 7);
                if (!stair)
                    CHECK(!walk);
                else if (r.x >= (sign > 0 ? -1778.f : -1764.f) && r.x <= -1621) {
                    if (!walk)
                        std::fprintf(stderr, "Q10 x=%.2f direction=%d\n", r.x, sign);
                    CHECK(walk);
                    // A fresh detector must also work when play starts mid-flight.
                    if (r.x >= -1763 && r.x <= -1635)
                        CHECK(Stairs{}.update(p, heading, ground));
                } else if (sign < 0 && r.x < -1775.f)
                    CHECK(!walk);
            }
        }
    }
};

struct Model {
    enum Shape {
        StairsX,
        StairsZ,
        Flat,
        Ramp,
        Curb,
        Pit,
        Missing,
        Hole,
        BadHeight,
        BadNormal
    } shape{StairsX};
    int calls{};
    float width{11.f}, rise{5.f};
    static bool surface(void* context, Vec p, float& y, Vec& n) {
        auto& m = *static_cast<Model*>(context);
        ++m.calls;
        n = {0, 1, 0};
        y = 0;
        switch (m.shape) {
        case StairsX:
        case StairsZ:
            y = m.rise * std::clamp(1.f + std::floor((m.shape == StairsX ? p.x : p.z) / m.width), 0.f, 8.f);
            break;
        case Flat:
            break;
        case Ramp:
            y = p.x * .3f;
            n = unit({-.3f, 1, 0}, {});
            break;
        case Curb:
            y = p.x > 0 ? 6.f : 0.f;
            break;
        case Pit:
            y = std::abs(p.x) <= 4 ? -5.f : 0.f;
            break;
        case Hole:
            return p.x == 0;
        case Missing:
            return false;
        case BadHeight:
            y = nanValue;
            break;
        case BadNormal:
            n = {0, nanValue, 0};
            break;
        }
        return true;
    }
    Ground ground() { return {this, nullptr, surface}; }
};
} // namespace

int main() {
    Profile("stairs.csv").verify(true);
    Profile("slope.csv").verify(false);

    Stairs s;
    Model m;
    CHECK(!s.update({-29, 0, 0}, east, m.ground()));
    CHECK(s.update({-12, 0, 0}, east, m.ground())); // approach before the first rise
    CHECK(s.update({-12, 0, 0}, {}, m.ground()));
    CHECK(!s.update({-12, 0, 0}, west, m.ground())); // turn away instead
    CHECK(s.update({89, 40, 0}, west, m.ground()));  // approach from the upper landing
    for (int i = 89; i >= -16; --i) {
        const float y = std::clamp((float(i) + 5.f) * 5.f / 11.f, 0.f, 40.f);
        const bool walk = s.update({float(i), y, 0}, west, m.ground());
        if (i >= -5)
            CHECK(walk);
        if (i <= -13)
            CHECK(!walk);
    }
    for (int i = -12; i <= 95; ++i) {
        const float y = std::clamp((float(i) + 5.f) * 5.f / 11.f, 0.f, 40.f);
        const bool walk = s.update({float(i), y, 0}, east, m.ground());
        if (i <= 82)
            CHECK(walk);
        if (i >= 90)
            CHECK(!walk);
    }
    m.shape = Model::StairsZ;
    s.reset();
    CHECK(s.update({0, 20, 35}, {}, m.ground()));
    for (int i = 0; i < 120; ++i)
        CHECK(s.update({0, 20, 35}, {}, m.ground()));
    CHECK(!s.update({0, 40, 150}, {}, m.ground()));

    m.shape = Model::StairsX;
    m.width = 8;
    m.rise = 3.5f;
    CHECK(s.update({4, 2, 0}, {1, 0, 1}, m.ground()));
    s.reset();
    for (auto shape : {Model::Flat, Model::Ramp, Model::Curb, Model::Pit, Model::Missing, Model::BadHeight,
                       Model::BadNormal}) {
        m.shape = shape;
        for (int i = -30; i <= 30; ++i) {
            m.calls = 0;
            CHECK(!s.update({float(i), 0, 0}, east, m.ground()));
            CHECK(m.calls <= (shape == Model::Flat ? 4 : 7));
        }
    }
    m.shape = Model::StairsX;
    CHECK(s.update({0, 0, 0}, east, m.ground()));
    m.shape = Model::Hole;
    CHECK(!s.update({}, east, m.ground()));
    m.shape = Model::StairsX;
    CHECK(s.update({}, east, m.ground()));
    m.shape = Model::Flat;
    CHECK(s.update({6.f, 0, 0}, east, m.ground()));
    CHECK(!s.update({7.5f, 0, 0}, east, m.ground()));
    CHECK(!s.update({}, east, {}));
    CHECK(!s.update({nanValue, 0, 0}, east, m.ground()));
    CHECK(!s.update({}, {1.e20f, 0, 0}, m.ground()));
    CHECK(!s.update({1.e20f, 0, 0}, {}, m.ground()));
    std::puts("Stairs: Q10, Q01, synthetic and invalid surfaces passed");
}
