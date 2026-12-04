#pragma once

#include "core/characters/actor.h"
#include "core/effects/render_backend.h"
#include "core/effects/shadow_projection.h"

#include <array>
#include <memory>
#include <span>

namespace pal4::portable {

// Runtime-only character silhouette and BSP triangle projection. The actor
// renderer is privately rebuilt so mask generation cannot mutate the live
// player renderer or its animation producer.
class ChapterCharacterShadowPass {
public:
    ChapterCharacterShadowPass(RenderBackend&, const Actor&, bool darkCaster=false);
    ~ChapterCharacterShadowPass();
    ChapterCharacterShadowPass(const ChapterCharacterShadowPass&) = delete;
    ChapterCharacterShadowPass& operator=(const ChapterCharacterShadowPass&) = delete;

    void Update(std::span<const Matrix> frames, const Matrix& model,
                const std::array<float, 3>& sunDirection, float strength = 0.55f);
    void SetProjectionStrength(float strength);
    ShadowProjectionStats Draw(const ShadowProjectionQuery&);
    RenderTexturePixels CaptureMask() const;
    bool Ready() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
