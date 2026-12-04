#pragma once
#include <optional>

// Shared by game hosts and UI implementations; no CEGUI or RmlUi dependency.
enum class MainMenuAction { new_game, load_game, exit, movie, information, about, quest, picture, settings };

namespace pal4::portable {
// Input is in the original 800x600 canvas, as used by existing Chapter hosts.
// Actions must be available when PointerUp/ActivateSelection returns, before
// the host's next TakeAction, rather than waiting for Draw or another frame.
class MainMenuView {
public:
    virtual ~MainMenuView() = default;
    virtual void Draw(float elapsed) = 0;
    virtual void SuspendUi() = 0;
    virtual void ResumeUi() = 0;
    virtual void PointerMove(float x, float y) = 0;
    virtual void PointerDown() = 0;
    virtual void PointerUp() = 0;
    virtual void PointerCancel() = 0;
    virtual void MoveSelection(int delta) = 0;
    virtual void ActivateSelection() = 0;
    virtual void SetPictureUnlocked(bool unlocked) = 0;
    virtual void SetSettingsAvailable(bool) {}
    virtual void SetAlternateMode(bool) {}
    virtual std::optional<MainMenuAction> TakeAction() = 0;
    virtual void AbandonGraphics() noexcept = 0;
};

class LoadingView {
public:
    virtual ~LoadingView() = default;
    virtual void Draw(float progress, float elapsed) = 0;
    virtual void AbandonGraphics() noexcept = 0;
};
} // namespace pal4::portable
