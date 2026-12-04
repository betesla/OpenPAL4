#pragma once

#include "core/scene/game_world_frame_processor.h"
#include "core/combat/combat_scene_frame_runtime.h"

#include <cstdint>

namespace pal4::portable {
class GameCameraSystem;

// A full 519C50 provider validates its arena and camera identity, and requires
// an active device frame for its render operations. Partial shadow/character
// adapters do not implement this capability.
class IChapterWorldFrameRuntime : public IGameWorldFrameRuntime {
public:
    virtual void ValidateFrameOwners(std::uint32_t arena,
        std::uint32_t camera, const GameCameraSystem&) const = 0;
};

// Call-local mapping from the application render token to the live camera
// identity consumed by the complete 519C50 runtime. All owners are borrowed.
class ChapterWorldFrameContext final : public ICombatSceneFrameWordSource,
                                       public ICombatArenaFrameProcessor {
public:
    ChapterWorldFrameContext(std::uint32_t arena, IChapterWorldFrameRuntime&);
    void Begin(std::uint32_t frame, std::uint32_t camera,
               const GameCameraSystem& camera_owner);
    void End();
    [[nodiscard]] std::uint32_t ReadFrameWord(std::uint32_t frame) override;
    [[nodiscard]] std::uint32_t ManagerToken() const override;
    void ProcessFrame(std::uint32_t manager, std::uint32_t camera) override;

private:
    std::uint32_t arena_, frame_{}, camera_{};
    const GameCameraSystem* camera_owner_{};
    IChapterWorldFrameRuntime& runtime_;
    bool processing_{};
};
} // namespace pal4::portable
