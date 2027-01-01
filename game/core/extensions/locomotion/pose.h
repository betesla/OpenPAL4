// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

namespace pal4::locomotor {
constexpr int capacity = 256;
struct Vec {
    float x{}, y{}, z{};
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator-() const { return {-x, -y, -z}; }
    Vec operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec operator/(float s) const { return *this * (1.f / s); }
    float dot(Vec b) const { return x * b.x + y * b.y + z * b.z; }
    Vec cross(Vec b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
    float length2() const { return dot(*this); }
    float length() const { return std::sqrt(length2()); }
    bool valid() const { return length2() < 1.e12f; }
};
inline Vec unit(Vec v, Vec fallback) {
    float n = v.length();
    return n > 1.e-6f ? v / n : fallback;
}
inline float saturate(float x) { return std::clamp(x, 0.f, 1.f); }
inline Vec rotate(Vec v, Vec axis, float radians) {
    float c = std::cos(radians), s = std::sin(radians);
    return v * c + axis.cross(v) * s + axis * (axis.dot(v) * (1 - c));
}
// RenderWare basis vectors and metadata. Preserve every non-geometric word.
struct Matrix {
    Vec right{1, 0, 0};
    uint32_t flags{3};
    Vec up{0, 1, 0};
    uint32_t pad1{};
    Vec at{0, 0, 1};
    uint32_t pad2{};
    Vec pos{};
    uint32_t pad3{};
    Vec vector(Vec v) const { return right * v.x + up * v.y + at * v.z; }
    Vec point(Vec v) const { return pos + vector(v); }
    Vec inverseVector(Vec v) const { return {v.dot(right), v.dot(up), v.dot(at)}; }
};
static_assert(sizeof(Matrix) == 64);
struct Leg {
    int thigh{-1}, calf{-1}, foot{-1}, toe{-1};
    Vec heelLocal{}, ballLocal{};
};
struct Attachment { int slot{}, owner{}; bool onStep{}; Matrix rest{}; };
struct Rig {
    int count{}, parent[capacity]{};
    int pelvis{-1}, spine{-1};
    Leg legs[2]{};
    std::span<const Attachment> links{};
    bool below(int child, int ancestor) const {
        if (ancestor < 0 || child >= count)
            return false;
        while (child > ancestor)
            child = parent[child];
        return child == ancestor;
    }
};
struct Ground {
    void* context{};
    bool (*sample)(void*, Vec probe, float& height){};
    bool (*surface)(void*, Vec probe, float& height, Vec& normal){};
};
} // namespace pal4::locomotor
