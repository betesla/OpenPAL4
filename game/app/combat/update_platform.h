#pragma once
#include "core/combat/update_host.h"
#include <memory>

class ChapterUiFrameManager;
class ChapterUiSession;
namespace pal4::portable {struct ChapterHost;class ChapterCombatSystemOwner;}
namespace pal4::sdl_game {
class Ui;

// Borrows the actual gameplay page and frame manager. ChapterCombatUpdateHost
// retains the shared Scene-result handoff; this implements its SDL operations.
class ChapterCombatUpdatePlatform final:public portable::IChapterCombatUpdatePlatform {
public:
    ChapterCombatUpdatePlatform(portable::ChapterHost&,portable::ChapterApplicationStates&,
        portable::ChapterCombatSystemOwner&,Ui&,ChapterUiSession&,ChapterUiFrameManager&);
    ~ChapterCombatUpdatePlatform();
    ChapterCombatUpdatePlatform(const ChapterCombatUpdatePlatform&)=delete;
    ChapterCombatUpdatePlatform& operator=(const ChapterCombatUpdatePlatform&)=delete;
    portable::ICombatSceneUpdateHost& SceneUpdateHost() noexcept;
    void UpdateCombatUi(double) override;
    void CleanupCombatScriptCache() override;
    void RequestAlternateFailureState() override;
    void RenderUi();
    float Elapsed() const noexcept;
    // Consume after ChapterApplicationStates::Update has returned. The caller
    // must enter the real PALIV_GAME_OVER owner; this request is not a completed
    // state transition and must not be interpreted as returning to Scene.
    bool TakeGameOverRequest();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
