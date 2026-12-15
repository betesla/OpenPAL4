#pragma once
#include "core/scene/scene.h"
#include "core/effects/render_submission.h"
#include <cstddef>
#include <span>
#include <functional>

namespace pal4::portable {
class SceneRenderQueue;
struct ClumpDistanceSource;
struct SceneRenderStats {
    std::size_t source_draws{}, atomics{}, triangles{}, textures{};
    std::size_t lightmap_draws{}, uv_animation_draws{}, trilinear_textures{};
    // Historical report field; zero when a full GPU mip chain is available.
    std::size_t trilinear_base_level_only_textures{};
    std::size_t alpha_textures{}, split_draws{};
    std::size_t positive_uv_triangles{},mixed_positive_uv_triangles{},unattached_patch_atomics{};
    // Load-time original8449 callback binding, not current blend state.
    std::size_t alpha_queue_atomics{};
    bool native_dff{};
};
// Winding in the renderer's clip coordinates. Platform sample-center
// conversions belong to the graphics device, never to game geometry.
enum class SceneCulling { none, clockwise, counter_clockwise };
struct SceneRenderOptions {
    SceneCulling culling{SceneCulling::none};
    float alpha_cutoff{.1f};
    bool sky{};
    SceneRenderQueue* alpha_queue{};
    // Synchronous original Atomic callback, after frustum visibility and before
    // 8450/draw. Its per-draw visibility/color values overlay the frame's
    // appearance; UV transforms continue to come from that frame appearance.
    // Renderers consume the returned view before requesting another Atomic.
    std::function<std::span<const DrawAppearance>(std::size_t)> atomic_appearance;
    // The callable's copies are interchangeable and retain no private mutable
    // state; these options remain unchanged throughout a world Render call.
    bool reuse_atomic_appearance{};
    // Optional native-DFF diagnostic sink, copied into deferred commands. Its captures
    // must own their data; no frame-local borrowed observer pointer is stored.
    std::function<void(const SceneSubmission&)> submission_observer;
    // The appearance callback evaluates scene data without submitting draws or
    // changing the active camera, geometry, or frame transforms.
    bool atomic_appearance_read_only{};
    // If the world pass owns an alpha queue, this camera position enables
    // delayed BSP and environment DFF draws with no explicit sort distance.
    std::optional<std::array<float,3>> world_alpha_sort_eye{};
};

// Resource/draw boundary consumed by game composition. No SDL, GL, EGL,
// RenderWare object or platform window type crosses this interface.
class SceneRenderer {
public:
    virtual ~SceneRenderer() = default;
    // Transactional replacement: a rejected upload keeps previous resources.
    virtual void Build(const Scene& scene) = 0;
    // Called within the device's active frame. Appearance contains evaluated
    // game material/UV state; the backend does not advance game clocks.
    virtual void Render(std::span<const DrawAppearance> appearance={},
                        const SceneRenderOptions& options={}) = 0;
    virtual const SceneRenderStats& stats() const = 0;
    virtual std::shared_ptr<const ClumpDistanceSource> DistanceSource() const {return {};}
};
}
