#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace pal4::vulkan::landscape {
struct Vertex {
    float position[3], normal[3], uv[2];
    std::uint8_t tint[4], light[4];
};
struct Draw {
    std::uint32_t first, count, albedo, normal, kind;
    float roughness, gain, variation;
};
struct View {
    std::array<float,3> eye, forward;
    float tanHalfFovX;
};
struct Texture {
    std::uint32_t width, height;
    std::vector<std::uint8_t> rgba;
};
struct Package {
    // V2: sampled micro-surface albedo and tangent normal. Indirect light
    // lives in light.gba and static sun visibility moves to tint.a.
    std::optional<std::array<std::uint32_t,2>> detail;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Draw> draws;
    std::vector<Texture> textures;
    std::vector<View> views;
};
static_assert(sizeof(Vertex)==40 && sizeof(Draw)==32 && sizeof(View)==28);
Package LoadPackage(const std::filesystem::path&);
}
