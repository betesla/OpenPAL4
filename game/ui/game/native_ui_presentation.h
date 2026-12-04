#pragma once
#include <cstdint>
#include <functional>
#include <string_view>
#include <span>
#include <optional>
#include <memory>
#include <vector>
#include "ui/game/ui_sound_event.h"

struct IntroductionRecord;
namespace pal4::portable { class DialogServices; struct TextWindowSnapshot; class PromptView; enum class PromptKind; struct PlayerDisplaySettings; struct PlayerDisplayMode; struct PlayerMonitor; struct PlayerSettingOption; }

namespace pal4 {
namespace portable {class DrawOverlayView;class SlotListView;class SystemMenuView;class SystemOverlayView;class RoleStateView;class PopupMenuView;class PropertyView;class InventoryPageView;class ControlPageView;class RoleSelectorView;class PoetryView;}
// Transitional UI presentation boundary for the native game. The platform session
// owns this object; game commands and child-page services stay with their owners.
// No CEGUI layout, input or renderer object is exposed to the replacement.
struct NativeUiControlState { bool visible{}, enabled{}; };
class INativeUiPresentation {
public:
    virtual ~INativeUiPresentation() = default;
    // Controller navigation queries source control names without exposing a
    // renderer handle. Activation uses the presentation's ordinary input path.
    virtual NativeUiControlState QueryControl(std::string_view) { return {}; }
    virtual bool ActivateControl(std::string_view) { return false; }
    virtual void SetStorySpeedIndicator(unsigned) {}
    // Display changes are platform-owned transactions. The request callback
    // only queues work; it must not Reset a device during UI dispatch/render.
    virtual void BindPlayerDisplaySettings(
        std::function<portable::PlayerDisplaySettings()>,
        std::function<std::vector<portable::PlayerDisplayMode>()>,
        std::function<void(const portable::PlayerDisplaySettings&)>) {}
    virtual void CompletePlayerDisplaySettings(bool,std::string_view,const portable::PlayerDisplaySettings&) {}
    virtual void BindPlayerSettingsOptions(
        std::function<std::vector<portable::PlayerMonitor>()>,
        std::function<std::vector<portable::PlayerSettingOption>()>,
        std::function<void(const std::vector<portable::PlayerSettingOption>&)>) {}
    virtual void PrepareDisplayDeviceReset() {}
    virtual void CompleteDisplayDeviceReset() {}
    virtual void SetVisible(bool) = 0; // Main menu visibility.
    virtual bool Visible() const noexcept = 0;
    virtual void SetLoadingVisible(bool) = 0;
    virtual bool LoadingReady() const noexcept = 0;
    virtual bool LoadingVisible() const noexcept = 0;
    virtual void UpdateLoadingProgress(float) = 0;
    virtual void PrepareDialogue() = 0;
    virtual bool DialogueReady() const noexcept = 0;
    virtual bool DialogueVisible() const noexcept = 0;
    virtual void ShowDialogueText(std::string_view utf8) = 0;
    virtual void SetDialoguePortrait(std::string_view name,bool left) = 0;
    virtual bool ConfirmDialogue() = 0;
    virtual void HideDialogue() = 0;
    virtual void SetDialogueAttached(bool) = 0;
    virtual void BindDialogueConfirm(std::function<void()>) = 0;
    virtual const portable::DialogServices& Dialogue() const = 0;
    virtual void ShowIntroduction(std::span<const IntroductionRecord>,std::function<void()> close,
                                  std::function<void(bool)> panel_changed) = 0;
    virtual void HideIntroduction() = 0;
    virtual bool IntroductionVisible() const noexcept = 0;
    virtual bool IntroductionPanelVisible() const noexcept = 0;
    virtual bool HandleIntroductionKey(std::uint32_t scan) = 0;
    virtual std::optional<std::uint32_t> IntroductionRecordId() const = 0;
    virtual portable::TextWindowSnapshot IntroductionSnapshot() const = 0;
    virtual void PrepareTutorial() = 0;
    virtual bool TutorialReady() const noexcept = 0;
    virtual std::shared_ptr<portable::PoetryView> CreatePoetry(unsigned index) = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateTemperature() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateStatusWindow(bool repeat) = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateQuickCombat() = 0;
    virtual void ShowTutorialText(std::string_view utf8,std::uint32_t key) = 0;
    virtual bool TutorialVisible() const noexcept = 0;
    virtual void CloseTutorial() = 0;
    virtual void ScrollTutorial(float delta) = 0;
    virtual portable::TextWindowSnapshot TutorialSnapshot() const = 0;
    virtual void ShowMinimapHintText(std::string_view utf8,float x,float y) = 0;
    virtual void CloseMinimapHint() = 0;
    virtual bool MinimapHintVisible() const noexcept = 0;
    virtual portable::TextWindowSnapshot MinimapHintSnapshot() const = 0;
    virtual void PrepareHint() = 0;
    virtual bool HintReady() const noexcept = 0;
    virtual void ShowHintText(std::string_view utf8,float x,float y) = 0;
    virtual bool HintVisible() const noexcept = 0;
    virtual void CloseHint() = 0;
    virtual portable::TextWindowSnapshot HintSnapshot() const = 0;
    virtual void BindHintOrderChanged(std::function<void()>) = 0;
    virtual std::shared_ptr<portable::PromptView> CreatePrompt(portable::PromptKind) = 0;
    virtual std::uint64_t ActivePromptOrder() const = 0;
    virtual void HandlePromptKey(std::uint32_t scan) = 0;
    virtual std::shared_ptr<portable::SlotListView> CreateSlotList() = 0;
    virtual std::shared_ptr<portable::SlotListView> LoadList() const = 0;
    virtual bool LoadListVisible() const = 0;
    virtual std::shared_ptr<portable::SlotListView> CreateSaveSlotList() = 0;
    virtual std::shared_ptr<portable::SlotListView> SaveList() const = 0;
    virtual bool SaveListVisible() const = 0;
    virtual std::shared_ptr<portable::SystemMenuView> CreateSystemMenu() = 0;
    virtual std::shared_ptr<portable::SystemMenuView> SystemMenu() const = 0;
    virtual bool SystemMenuVisible() const = 0;
    virtual portable::SystemOverlayView& SystemOverlay() = 0;
    virtual std::shared_ptr<portable::RoleStateView> CreateRoleState() = 0;
    virtual std::shared_ptr<portable::RoleStateView> RoleState() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateShopSelector() = 0;
    virtual std::shared_ptr<portable::ControlPageView> ShopSelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateSmith() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Smith() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateTrade() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Trade() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateSceneHud() = 0;
    virtual std::shared_ptr<portable::ControlPageView> SceneHud() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateMinimap() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Minimap() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatRole() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatRole() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatEventOutput() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatEventOutput() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatMagicSelector() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatMagicSelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatPropertySelector() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatPropertySelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatStuntSelector() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatStuntSelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatMain() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatMain() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatAction() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatAction() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatEnding() = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatEnding() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCombatHint(unsigned index) = 0;
    virtual std::shared_ptr<portable::ControlPageView> CombatHint(unsigned index) const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateHelp() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Help() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateWorldMap() = 0;
    virtual std::shared_ptr<portable::ControlPageView> WorldMap() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateSelectDialog() = 0;
    virtual std::shared_ptr<portable::ControlPageView> SelectDialog() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateInnSelector() = 0;
    virtual std::shared_ptr<portable::ControlPageView> InnSelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateMission() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Mission() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateMagic() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Magic() const = 0;
    virtual std::shared_ptr<portable::InventoryPageView> CreateEquipment() = 0;
    virtual std::shared_ptr<portable::InventoryPageView> Equipment() const = 0;
    virtual std::shared_ptr<portable::PropertyView> CreateProperty() = 0;
    virtual std::shared_ptr<portable::PropertyView> Property() const = 0;
    virtual std::shared_ptr<portable::PopupMenuView> CreatePopupMenu() = 0;
    virtual std::shared_ptr<portable::PopupMenuView> PopupMenu() const = 0;
    virtual std::shared_ptr<portable::RoleSelectorView> CreateRoleSelector() = 0;
    virtual std::shared_ptr<portable::RoleSelectorView> RoleSelector() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateJumpHintProgress() = 0;
    virtual std::shared_ptr<portable::ControlPageView> JumpHintProgress()const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreatePuzzle() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Puzzle()const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateJigsaw() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Jigsaw()const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateQuiz() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Quiz() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateCast() = 0;
    virtual std::shared_ptr<portable::ControlPageView> Cast() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateMoviePreview() = 0;
    virtual std::shared_ptr<portable::ControlPageView> MoviePreview() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreateMoviePlay() = 0;
    virtual std::shared_ptr<portable::ControlPageView> MoviePlay() const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreatePicturePreview() = 0;
    virtual std::shared_ptr<portable::ControlPageView> PicturePreview()const = 0;
    virtual std::shared_ptr<portable::ControlPageView> CreatePictureView() = 0;
    virtual std::shared_ptr<portable::ControlPageView> PictureView()const = 0;
    virtual std::shared_ptr<portable::DrawOverlayView> CreateDrawOverlayBatch() = 0;
    // Retained topmost decoration batch, drawn after every GUI frame. The game
    // owner controls contents/visibility; the presentation keeps only a weak ref.
    virtual std::shared_ptr<portable::DrawOverlayView> CreatePersistentDrawOverlayBatch() = 0;
    virtual std::shared_ptr<portable::DrawOverlayView> DrawOverlay()const noexcept = 0;
    virtual void AdvanceTime(float) = 0;
    virtual void Render() = 0; // Inside the caller's begun camera frame.
    virtual bool ProcessMessage(std::uintptr_t window, std::uint32_t message,
                                std::uint32_t wparam, std::uint32_t lparam) = 0;
    virtual void BindControlFeedback(std::function<void(SoundEvent)>) = 0;
};
}
