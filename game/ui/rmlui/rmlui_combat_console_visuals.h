#pragma once

#include "core/characters/native_animation_event_queue_runtime.h"
#include <memory>
#include <string_view>

class ChapterCombatEndingTasks;
class ICombatEndingWindowPort;
namespace pal4::portable {class ChapterCombatSystemOwner;class DrawOverlayView;class SoundServices;}
namespace pal4::sdl_game {
class ChapterCombatLiveBattle;
class ChapterCombatPlatform;

// Takes the original live console queue over from actor activity at Ending.
// Retire before destroying the live battle or its platform.
class RmlCombatConsoleVisuals final : public IAnimationEventQueueActivityRuntime {
public:
    RmlCombatConsoleVisuals(portable::ChapterCombatSystemOwner&,portable::SoundServices&,
                            std::shared_ptr<portable::DrawOverlayView>);
    ~RmlCombatConsoleVisuals() override;
    RmlCombatConsoleVisuals(const RmlCombatConsoleVisuals&)=delete;
    RmlCombatConsoleVisuals& operator=(const RmlCombatConsoleVisuals&)=delete;
    void Bind(ChapterCombatPlatform&,ChapterCombatLiveBattle&);
    bool Bound() const noexcept;
    void ShowVictory();
    void ShowRank(std::uint32_t child,::ChapterCombatEndingTasks&,::ICombatEndingWindowPort&);
    void ShowDefeat(std::string_view imageset,std::string_view name,float scale,float x,float y);
    // Called in the original console-render phase. Combat frame hooks advance
    // ConsoleAnimations themselves, once per simulation step.
    void Render();
    void Reset();
    void Retire();
    void DeleteAnimation(std::uint32_t) override;
    void AdvanceAnimation(std::uint32_t,float) override;
    void CallAnimationEvent(std::uint32_t,std::uint32_t) override;
    std::uint32_t AnimationFinished(std::uint32_t) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
