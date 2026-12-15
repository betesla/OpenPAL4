#pragma once
#include "core/combat/update_host.h"
#include <functional>
#include <memory>

namespace pal4::portable {struct ChapterHost;class ChapterCombatSystemOwner;}
namespace pal4::sdl_game {
class RmlCombatActivities;
// Owns the shared Combat update handoff; the callbacks borrow the live UI.
class RmlCombatUpdatePlatform final : public portable::IChapterCombatUpdatePlatform {
public:
    RmlCombatUpdatePlatform(portable::ChapterHost&,portable::ChapterApplicationStates&,
        portable::ChapterCombatSystemOwner&,RmlCombatActivities&,std::function<void()> renderUi);
    ~RmlCombatUpdatePlatform();
    portable::ICombatSceneUpdateHost& SceneUpdateHost() noexcept;
    void UpdateCombatUi(double) override;
    void CleanupCombatScriptCache() override;
    void RequestAlternateFailureState() override;
    void RenderUi();
    float Elapsed() const noexcept;
    bool TakeGameOverRequest();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
