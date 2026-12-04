#pragma once

#include "core/characters/actor.h"
#include "core/session/shadow_frame.h"

namespace pal4::portable {
struct ChapterHost;

// Actual chapter scene consumers shared by ordinary Scene and 519C50.
// The caller prepares actor resources and begins the device frame first.
class ChapterWorldFramePhases final {
public:
    ChapterWorldFramePhases(ChapterHost&, const Matrix&, std::uint32_t camera);
    void SetShadowStage(ChapterShadowStage);
    void PrepareActors();
    void RenderGameObjects(std::uint32_t camera);
    void PlayerCameraPass(std::uint32_t camera);
    void NpcCameraPass(std::uint32_t camera);
    void RenderPlayers(std::uint32_t camera);
    void RenderNpcs(std::uint32_t camera);
    void RenderMonsters(std::uint32_t camera);
private:
    void CheckCamera(std::uint32_t) const;
    ChapterHost& host_;
    const Matrix& view_projection_;
    std::array<float, 3> eye_;
    std::uint32_t camera_;
    ChapterShadowStage shadow_stage_{ChapterShadowStage::before_world};
    std::vector<Matrix> frames_;
};
} // namespace pal4::portable
