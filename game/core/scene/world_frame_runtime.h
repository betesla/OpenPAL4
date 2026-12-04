#pragma once

#include "core/scene/world_frame_context.h"
#include "core/characters/actor.h"

namespace pal4::portable {
struct ChapterHost;
class ChapterWorldFramePhases;

// Partial production 519C50 adapter. Unsupported manager phases fail explicitly;
// a successful world draw is never treated as a complete frame.
class ChapterWorldFrameRuntime final : public IChapterWorldFrameRuntime {
public:
    ChapterWorldFrameRuntime(ChapterHost&, std::uint32_t arena,
                             std::uint32_t camera, const Matrix& view_projection);
    void ValidateFrameOwners(std::uint32_t, std::uint32_t,
                             const GameCameraSystem&) const override;
    void ProcessFrame(std::uint32_t, std::uint32_t) override;
    std::uint32_t ReadWord(std::uint32_t) override;
    std::uint8_t ReadByte(std::uint32_t) override;
    std::uint32_t Call(GameWorldFrameOperation, std::uint32_t,
                       std::uint32_t) override;
private:
    ChapterHost& host_;
    const Matrix& view_projection_;
    ChapterWorldFramePhases* phases_{};
    std::uint32_t arena_, camera_;
    bool processing_{}, state_applied_{}, world_drawn_{}, scene_pass_{};
};
} // namespace pal4::portable
