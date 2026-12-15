#pragma once
#include "core/characters/actor.h"
#include <memory>

namespace pal4::portable {
struct ChapterHost;class ChapterCombatSystemOwner;class RenderBackend;class CombatCameraProvider;
class EffectPlayback;class ICombatSceneUpdateHost;class ICombatScreenCatalog;
class ChapterCombatRenderPlatform;class ChapterCombatModelLifecycle;
}
namespace pal4::sdl_game {
class ChapterCombatRenderHooksOwner;
// Owns the real world-frame context, render platform and model lifecycle.
// Dependencies and the mutable original camera frame outlive the assembly.
class ChapterCombatFrameAssembly final {
public:
    ChapterCombatFrameAssembly(portable::ChapterHost&,portable::ChapterCombatSystemOwner&,
        portable::RenderBackend&,portable::CombatCameraProvider&,portable::EffectPlayback&,
        ChapterCombatRenderHooksOwner&,portable::ICombatSceneUpdateHost&,portable::ICombatScreenCatalog&,
        std::uint32_t arenaToken,std::uint32_t cameraToken,portable::Matrix&);
    ~ChapterCombatFrameAssembly();
    portable::ChapterCombatRenderPlatform& Render() noexcept;
    portable::ChapterCombatModelLifecycle& Models() noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
