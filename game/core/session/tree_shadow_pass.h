#pragma once

#include "core/scene/arena.h"
#include "core/characters/character_shadow_pass.h"

#include <array>
#include <memory>

namespace pal4::portable {
class SceneWorldRenderer;

struct ChapterTreeShadowStats {
    std::uint32_t environment_atomic_casters{};
    std::uint32_t bsp_sector_casters{};
    std::uint32_t active_casters{};
    std::uint32_t source_triangles{};
    std::uint32_t ready_masks{};
    std::uint32_t pending_masks{};
    std::uint32_t mask_updates{};
    std::uint32_t projected_triangles{};
};

// Builds runtime-only static silhouette masks from verified Q01 foliage
// material families in original environment atomics and BSP sectors.
class ChapterTreeShadowPass {
public:
    ChapterTreeShadowPass(RenderBackend&,const ArenaResources&);
    ~ChapterTreeShadowPass();
    ChapterTreeShadowPass(const ChapterTreeShadowPass&)=delete;
    ChapterTreeShadowPass& operator=(const ChapterTreeShadowPass&)=delete;

    void SetEnabled(bool);
    bool Enabled()const;
    // Mask refreshes are bounded to one static caster per call. Call while the
    // device is idle; small sun changes reuse the previous mask and projection.
    void Update(const std::array<float,3>& sun_direction,float strength,unsigned refresh_budget=1,
                const std::array<float,3>& focus_position={});
    ShadowProjectionStats Draw(const SceneWorldRenderer&);
    void Invalidate();
    bool HasLiveResources()const;
    ChapterTreeShadowStats Stats()const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
