#pragma once
#include "core/effects/effect_playback.h"
#include <memory>
namespace pal4 {class INativeEffectSound;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatPreparePlaybackServices;
class ICombatPrepareSettings;class GameplayCrtRandom;class EffectRangeRandom;class RenderBackend;
}
namespace pal4::sdl_game {
// All supplied resources and the device outlive this owner. Consumers must
// retire their subscriptions and effects before Close or destruction.
class ChapterCombatEffects final {
public:
    ChapterCombatEffects(portable::ChapterCombatSystemOwner&,portable::RenderBackend&,
        portable::EffectPlayback::PlanLoader,portable::EffectTextures&,portable::GameplayCrtRandom&,
        portable::ParticleCounts&,portable::EffectObjectCounts&,portable::EffectRangeRandom&,
        INativeEffectSound&,portable::ICombatPrepareSettings&);
    ~ChapterCombatEffects();
    ChapterCombatEffects(const ChapterCombatEffects&)=delete;
    ChapterCombatEffects& operator=(const ChapterCombatEffects&)=delete;
    portable::EffectPlayback& Playback() noexcept;
    portable::CombatActorManagerIdentity& Manager() noexcept;
    portable::CombatPreparePlaybackServices& Prepare() noexcept;
    void ApplyCamera(portable::RenderDevice&);
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
