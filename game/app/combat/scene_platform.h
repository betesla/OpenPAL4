#pragma once
#include "core/combat/combat_scene_coordinator.h"
#include <array>
#include <cstdint>
#include <memory>
#include <functional>
#include <string_view>

namespace pal4 { class GameRenderState; class DialogManagerState; class ICombatSystemUiRuntime; }
namespace pal4::portable {
struct ChapterHost;
class ChapterCombatRuntime;
class ChapterCombatSystemOwner;
class CombatCameraProvider;
class CombatRuntimeOwner;
}
namespace pal4::sdl_game {
class Ui;
struct CombatSceneUiServices {
    std::function<void(bool)> suppressScenarioDialog;
    std::function<void()> closeChoice;
    std::function<void(std::string_view,std::function<void(std::uint32_t)>)> showChoice;
};

// Must address the real UIFrameManager +545 owner, not a display-only flag.
class ICombatUiFrameManager {
public:
    virtual ~ICombatUiFrameManager() = default;
    virtual void EnableFrameManager() = 0;
};

// All constructor dependencies and any bound CombatRuntimeOwner outlive this
// object; unbind only after Leave or rollback and before owner destruction.
class ChapterCombatScenePlatform final : public pal4::ICombatSceneServices,
                                         public pal4::ICombatSceneEntryRollback {
public:
    ChapterCombatScenePlatform(portable::ChapterHost&, Ui&,
        portable::ChapterCombatRuntime&, portable::ChapterCombatSystemOwner&,
        pal4::GameRenderState&, pal4::DialogManagerState&,
        portable::CombatCameraProvider&, ICombatUiFrameManager&,
        pal4::ICombatSystemUiRuntime&);
    ChapterCombatScenePlatform(portable::ChapterHost&, CombatSceneUiServices,
        portable::ChapterCombatRuntime&, portable::ChapterCombatSystemOwner&,
        pal4::GameRenderState&, pal4::DialogManagerState&,
        portable::CombatCameraProvider&, ICombatUiFrameManager&,
        pal4::ICombatSystemUiRuntime&);
    ~ChapterCombatScenePlatform() override;
    ChapterCombatScenePlatform(const ChapterCombatScenePlatform&) = delete;
    ChapterCombatScenePlatform& operator=(const ChapterCombatScenePlatform&) = delete;
    void BindCombat(portable::CombatRuntimeOwner&);
    void UnbindCombat(portable::CombatRuntimeOwner&);
    [[nodiscard]] bool IsBound() const noexcept { return combat_ != nullptr; }
    [[nodiscard]] bool UsesFrameManager(const ICombatUiFrameManager& manager) const noexcept {
        return &frame_manager_==&manager;
    }
    [[nodiscard]] bool UsesSystemUi(const pal4::ICombatSystemUiRuntime& ui) const noexcept {
        return &combat_ui_ == &ui;
    }
    void RollbackEntry() noexcept override;
    void EnableUi() override;
    void HideConsole() override;
    void HideScenarioDialog() override;
    void CloseHint() override;
    std::uint32_t GameFlag(std::uint32_t) override;
    void SetGameFlag(std::uint32_t,std::uint32_t) override;
    std::uint32_t SavedFlag(std::uint32_t) override;
    void SetSavedFlag(std::uint32_t,std::uint32_t) override;
    void AssignRequest(std::uint32_t) override;
    void SetupCamera() override;
    bool ForceNormal() override;
    std::uint32_t ChoiceMode() override;
    void SetWaitingState() override;
    void ShowChoice() override;
    void ActivateCamera(bool) override;
    std::uint8_t BeginCombat(std::uint32_t) override;
    void CloseCombatUi() override;
private:
    struct Life;
    portable::ChapterHost& host_;
    CombatSceneUiServices ui_;
    portable::ChapterCombatRuntime& request_;
    portable::ChapterCombatSystemOwner& system_;
    pal4::GameRenderState& game_;
    pal4::DialogManagerState& settings_;
    portable::CombatCameraProvider& camera_;
    ICombatUiFrameManager& frame_manager_;
    pal4::ICombatSystemUiRuntime& combat_ui_;
    portable::CombatRuntimeOwner* combat_{};
    std::array<std::uint32_t,2> saved_{};
    unsigned saved_mask_{};
    bool waiting_{};
    bool combat_ui_closed_{},leave_hint_closed_{};
    std::shared_ptr<Life> life_;
};
}
