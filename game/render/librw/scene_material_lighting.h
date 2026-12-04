#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

namespace pal4::portable { struct BspWorldSource; struct SceneDffSource; }
namespace rw { struct Atomic; struct Geometry; struct Texture; }

namespace pal4::graphics {

class SceneNormalMaps;

using SceneShadowMatrix = std::array<float,16>;
inline constexpr unsigned kSceneShadowTextureUnit=3;
inline constexpr unsigned kSceneSkyShadowTextureUnit=4;
inline constexpr unsigned kEffectParticleDepthTextureUnit=5;
inline constexpr unsigned kQ01LeafDetailTextureUnit=6;

struct SceneDirectionalShadowMap {
    // The caller binds a GL_LEQUAL comparison depth texture (linear filtering,
    // clamp to edge, no mipmaps) to the reserved scene shadow unit throughout
    // color submissions. A zero texture or strength disables shadow sampling.
    std::uint32_t texture{};
    SceneShadowMatrix world_to_clip{}; // Column-major GL clip transform.
    std::array<float,2> texel_size{};
    float depth_bias{.00025f};
    float slope_bias{.0008f};
    float radius{1.45f}; // PCF radius in texels.
    float strength{1.f};
};

struct SceneMaterialLightingStats {
    std::uint32_t opaque{}, alpha{}, foliage{}, ambient_only{}, unlit{}, actors{};
    std::uint32_t terrain{}, stone{}, wood{};
    std::uint32_t actor_skin{};
    std::uint32_t normal_mapped{};
    std::uint32_t shadow_receivers{};
    std::uint32_t actor_shadow_receivers{};
    std::array<std::uint32_t,3> q01_water_draws{}; // surface, falling water, mist
    std::array<std::uint32_t,2> q01_wood_detail_draws{}; // cabin, bark
    std::uint32_t foliage_replaced{}; // Selected native leaf draws in the color pass.
    std::uint32_t foliage_crossed{}; // Additional side-facing leaf cards in the color pass.
    std::array<std::uint32_t,4> ground_flora_replaced{};
    std::array<std::uint32_t,3> cabin_albedo_draws{},cabin_pbr_draws{};
};

enum class SceneMaterialKind { automatic, terrain, stone, wood, foliage, unlit };

struct SceneFoliageCross {
    std::array<float,4> pivot_scale{}; // World-space stem pivot and uniform scale.
    std::array<float,4> axis_angle{}; // Unit stem axis and signed radians.
};

using SceneBarkGeometryOverride = std::function<rw::Geometry*(rw::Atomic&)>;

// Preview-only Q01 leaf replacement. IDs refer to original DFF stream order,
// not the native render traversal order. The caller keeps the texture alive
// through the depth and color queues for this frame.
struct SceneFoliageReplacement {
    const portable::SceneDffSource* source{};
    std::span<const std::uint32_t> atomic_ids{};
    rw::Texture* diffuse{};
    rw::Texture* tip_diffuse{};
    rw::Texture* leaf_normal{};
    rw::Texture* tip_normal{};
    rw::Texture* bark_diffuse{};
    rw::Texture* bark_detail{}; // Packed GL tangent XY, roughness, and optional relative height in alpha.
    std::span<const float> cluster_light{}; // Stable per-card exposure from inner to outer canopy.
    std::span<const SceneFoliageCross> cross_cards{}; // Aligned with atomic_ids; empty disables extra cards.
    bool sunlight{};
    bool bark_axis{};
    bool bark_relief{true};
    bool bark_height{};
    // Optional diagnostic geometry, owned by the preview through all submissions.
    const SceneBarkGeometryOverride* bark_geometry{};
    rw::Texture* leaf_detail{}; // optional packed RG normal XY, B roughness, A weight
    rw::Texture* tip_detail{};
};

struct SceneGroundFloraReplacement {
    const portable::SceneDffSource* source{};
    std::array<std::int32_t,4> texture_indices{};
    std::array<rw::Texture*,4> textures{};
    std::array<rw::Texture*,4> details{}; // Tangent XY, roughness, detail weight (not coverage).
};

struct SceneCabinAtlases {
    const portable::BspWorldSource* source{};
    std::array<rw::Texture*,3> albedo{};
    std::array<rw::Texture*,3> detail{}; // RG tangent normal XY, B linear roughness
};

// Strict bindings are owned by the loader and must outlive deferred draws.
struct SceneSurfaceReplacement {
    const portable::BspWorldSource* bsp_source{};
    const portable::SceneDffSource* dff_source{};
    std::string_view texture_name{};
    std::span<const std::uint32_t> draw_ids{};
    rw::Texture* albedo{};
    rw::Texture* detail{}; // linear RG OpenGL tangent XY, B roughness
    bool detail_alpha_mask{}; // independent foliage relief weight, not diffuse coverage
    bool redraw_alpha{}; // audited DFF foliage only: same cutout in color and shadow
};

struct SceneMaterialLighting {
    // World-space vector from a surface toward the directional light.
    std::array<float,3> direction{-.45f,.8f,.25f};
    float ambient{.68f};
    float key{.46f};
    SceneMaterialLightingStats* stats{};
    bool light_actors{true};
    float actor_ambient{.62f};
    // The stock skin shader clamps its vertex lighting. Leave headroom for
    // real bind normals whose magnitudes are slightly above one.
    float actor_key{.32f};
    SceneMaterialKind (*classify)(std::string_view source_texture){};
    bool (*actor_skin)(std::string_view source_texture) noexcept{};
    float actor_skin_ambient{.82f};
    float actor_skin_key{.12f};
    float actor_ambient_neutral_mix{};
    float actor_wetness{}; // absorbed rain on native skinned actors, [0,1]
    std::array<float,3> ambient_color{1,1,1};
    std::array<float,3> key_color{1,1,1};
    // Applied to the original sky and other unlit diffuse materials.
    std::array<float,3> unlit_color{1,1,1};
    // Extra horizontal rotation of the authored Q01 sky texture.
    float q01_sky_rotation{};
    // The mountain backdrop becomes clean sky when real distant geometry is drawn.
    bool q01_geometry_mountains{};
    const SceneNormalMaps* normal_maps{};
    const SceneNormalMaps* q01_wood_details{}; // optional packed normal XY and roughness
    float normal_strength{.36f};
    // +1 for a green channel pointing along the sampled texture V axis;
    // -1 for a map authored with the opposite convention.
    float normal_green_sign{1};
    SceneDirectionalShadowMap directional_shadow{};
    bool actor_receive_shadows{true};
    bool q01_foliage_tuning{};
    // Blend audited Q01 cliff textures toward a uniform world-space projection.
    float q01_rock_projection{};
    // Fraction of the optional midday sky/ground fill and leaf transmission.
    float daylight_transport{};
    bool q01_short_turf{};
    // Top-down GL_LEQUAL comparison map, one world unit per texel, with a
    // depth span of 3490 world units. Only the published map is sampled.
    SceneDirectionalShadowMap sky_occlusion{};
    bool q01_water_tuning{};
    // Replay native water receivers into RGBA32F: N.xz, signed reflectance,
    // and native fragment depth. The caller owns the copied camera depth.
    bool q01_water_reflection_capture{};
    float water_seconds{},water_daylight{};
    // Q01 opt-in weather amounts in [0,1], with a shared animation time
    // for color and depth submissions of the same frame.
    float weather_wind{},weather_flow_seconds{},weather_rain{},weather_wetness{};
    std::array<float,4> campfire{}; // world position, warm local-light intensity
    SceneFoliageReplacement foliage_replacement{};
    SceneGroundFloraReplacement ground_flora_replacement{};
    SceneCabinAtlases q01_cabin_atlases{};
    std::span<const SceneSurfaceReplacement> surface_replacements{};
};

// Use while submitting and flushing the same scene to the shadow FBO. The
// caller manages the target, viewport and a camera with the light frustum.
// Keep realtime material classification enabled during caster submission.
class ScopedSceneShadowDepth {
public:
    explicit ScopedSceneShadowDepth(SceneShadowMatrix world_to_clip) noexcept
        : world_to_clip_(world_to_clip),previous_(current_){current_=&world_to_clip_;}
    ScopedSceneShadowDepth(const ScopedSceneShadowDepth&)=delete;
    ScopedSceneShadowDepth& operator=(const ScopedSceneShadowDepth&)=delete;
    ~ScopedSceneShadowDepth(){current_=previous_;}
    static const SceneShadowMatrix* Current() noexcept{return current_;}
private:
    SceneShadowMatrix world_to_clip_;
    const SceneShadowMatrix* previous_{};
    inline static thread_local const SceneShadowMatrix* current_{};
};

// Keep the scope alive through the actual draw of deferred material queues.
class ScopedSceneMaterialLighting {
public:
    explicit ScopedSceneMaterialLighting(bool enabled,SceneMaterialLighting settings={}) noexcept
        : settings_(settings),previous_(current_){current_=enabled?&settings_:nullptr;}
    ScopedSceneMaterialLighting(const ScopedSceneMaterialLighting&)=delete;
    ScopedSceneMaterialLighting& operator=(const ScopedSceneMaterialLighting&)=delete;
    ~ScopedSceneMaterialLighting(){current_=previous_;}
    static const SceneMaterialLighting* Current() noexcept{return current_;}
private:
    SceneMaterialLighting settings_;
    const SceneMaterialLighting* previous_{};
    inline static thread_local const SceneMaterialLighting* current_{};
};

} // namespace pal4::graphics
