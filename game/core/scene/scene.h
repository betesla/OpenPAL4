#pragma once
#include "texture_pixels.h"

#include <array>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>
#include <memory>

namespace pal4::portable {
struct BspWorldSource;
struct WorldSegmentIndex;
struct TextureBlocks;
struct SceneDffSource;

struct Vertex {
    float position[3], uv0[2], uv1[2], color[4];
};
struct Draw {
    std::uint32_t first, count;
    std::int32_t diffuse, lightmap;
    float color[4];
    std::array<std::string,8> uv_animations{};
};
using UvTransform=std::array<float,6>;
inline constexpr UvTransform kIdentityUv{1,0,0,1,0,0};
struct DrawAppearance {
    bool visible{};
    std::array<float,4> color{};
    std::array<UvTransform,2> uv{kIdentityUv,kIdentityUv};
    std::optional<float> sort_distance{};
    // Original geometry MODULATE state after shared material callbacks. Empty
    // denotes an explicit caller tint rather than an original flag snapshot.
    std::optional<bool> modulate_material{};
    bool preserve_native_uv{};
};
struct UvMaterialBindings {
    std::vector<std::array<std::string,8>> materials;
    // Actual world-material / prepend-Clump material visitation, with aliases.
    std::vector<std::uint32_t> traversal;
    std::vector<std::uint32_t> draw_materials;
};
// Preserve the two historical transport values. The remaining modes represent
// original RenderWare sampling states selected by world.flr.
enum class TextureFilter {linear, trilinear, nearest, nearest_mipmap_nearest,
                          nearest_mipmap_linear, linear_mipmap_nearest};
constexpr bool TextureUsesMipmaps(TextureFilter filter) {
    return filter!=TextureFilter::linear && filter!=TextureFilter::nearest;
}
enum class TextureAddress {repeat, clamp};
struct Texture {
    std::uint32_t width{}, height{};
    TexturePixels rgba;
    bool alpha{};
    TextureFilter filter{TextureFilter::trilinear};
    TextureAddress address{TextureAddress::repeat};
    // Immutable original block source. Clear when intentionally editing RGBA.
    std::shared_ptr<const TextureBlocks> blocks{};
    bool original_dds{}; // Original D3D9 DDS loader ignores the mask argument.
};
struct Scene {
    std::array<float, 3> minimum{}, maximum{}, saturation{};
    float brightness{};
    std::vector<Vertex> vertices;
    // Built after arena world loading; valid while these vertices remain immutable.
    std::shared_ptr<const WorldSegmentIndex> world_segment_index;
    std::vector<Draw> draws;
    // Populated by loaders preserving original atomic draw boundaries. Entries
    // are baked into the same world space as vertices, one center per draw.
    std::vector<std::array<float,3>> atomic_centers;
    std::vector<Texture> textures;
    // Only original BSP loading publishes this source. Historical flattened
    // transports and synthetic scenes do not invent world/sector topology.
    std::shared_ptr<const BspWorldSource> bsp_source{};
    // Original environment Clump source; absent in legacy flattened transports.
    std::shared_ptr<const SceneDffSource> dff_source{};
    std::shared_ptr<const UvMaterialBindings> uv_bindings{};
    std::shared_ptr<const std::vector<std::uint8_t>> uv_dictionary{};
};

// P4SC is a little-endian transport format, never a serialized host object.
// No GPU or operating-system dependencies belong in this reader.
Scene ReadScene(std::istream& stream);

struct OrbitCamera {
    std::array<float, 3> target{};
    float yaw{0.7f}, pitch{0.45f}, distance{1}, scale{1};
    void Fit(const Scene& scene);
    void Orbit(float horizontal, float vertical);
    void Zoom(float logarithmic_delta);
    std::array<float, 16> Matrix(float aspect) const;
};

}  // namespace pal4::portable
