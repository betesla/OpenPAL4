#pragma once

#include "core/scene/scene.h"
#include "core/effects/effect_render_state.h"
#include "render/librw/q01_material_lighting.h"
#include "render/librw/scene_material_lighting.h"
#include <memory>
#include <span>
#include <optional>

namespace rw { struct Atomic; struct Texture; struct Matrix; namespace gl3 {struct Im3DVertex;} }

namespace pal4::graphics {

enum class Pal4NormalResponse { opaque, foliage, unlit, terrain, stone, wood };
enum class Pal4SkyTreatment { stock, clear_gradient };

struct Pal4MaterialState {
    rw::Texture* diffuse{};
    rw::Texture* lightmap{};
    std::array<float,4> color{1,1,1,1};
    std::array<float,3> saturation{1,1,1};
    float brightness{}, alpha_cutoff{.1f};
    std::array<portable::UvTransform,2> uv{portable::kIdentityUv,portable::kIdentityUv};
    bool blend{};
    bool sky{};
    Pal4SkyTreatment sky_treatment{};
    Pal4NormalResponse normal_response{Pal4NormalResponse::opaque};
    rw::Texture* normal_map{};
    Q01WoodDetailKind q01_wood_detail{};
    bool q01_bark_axis{}; // Target-tree projection; independent of the relief map.
    bool q01_bark_height{}; // The target relief atlas has a height field in alpha.
    const SceneBarkGeometryOverride* q01_bark_geometry{};
    bool q01_foliage{};
    bool q01_ground_flora_hd{};
    bool q01_foliage_detail_masked{}; // packed alpha, independent of albedo tuning
    float q01_short_turf{}; // 1 painted grass, lower values for a grass-bearing fringe
    bool q01_mountain{};
    bool q01_surface_original_uv{}; // audited replacement: diffuse and detail share original UV
    bool q01_canopy{};
    portable::EffectParticleLook particle_look{};
    Q01WaterKind q01_water{};
    Q01WindKind q01_wind{};
    std::array<float,2> q01_wind_v{}; // original draw min V and max V
    Q01RainSurfaceKind q01_rain_surface{};
    bool q01_leaf_sunlight{};
    bool q01_leaf_cutout{}; // HD atlas: depth coverage, not blended translucency
    float q01_leaf_cluster{0.55f}; // zero for deep canopy; one for exposed leaves
    SceneFoliageCross q01_leaf_cross{};
    bool q01_leaf_cross_pass{};
    rw::Texture* q01_leaf_cross_diffuse{};
    rw::Texture* q01_leaf_cross_normal{};
    rw::Texture* q01_leaf_detail{};
    rw::Texture* q01_leaf_cross_detail{};
};

// A material specialization of librw GL3, not an independent renderer. Owns a
// library Shader and ObjPipeline, and reuses default GL3 geometry instancing.
class Pal4Pipeline {
public:
    Pal4Pipeline();
    ~Pal4Pipeline();
    Pal4Pipeline(const Pal4Pipeline&) = delete;
    Pal4Pipeline& operator=(const Pal4Pipeline&) = delete;
    // ScopedSceneShadowDepth selects depth rendering for eligible scene meshes.
    void Render(rw::Atomic& atomic,const Pal4MaterialState& state,
                std::optional<unsigned> mesh={});
    void RenderImmediate(std::span<rw::gl3::Im3DVertex>,rw::Matrix&,const Pal4MaterialState&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::graphics
