#pragma once

namespace pal4::sdl_game {

// Native pause, SDL WILL/DID and scene notifications may all refer to one
// suspension. Retry a failed write, but pause and resume the player only once.
class BackgroundSession {
public:
    bool Inactive() const { return inactive_; }

    template<class Save>
    void Request(Save save) { saved_ = save(); }

    template<class Save>
    bool Suspend(Save save, bool requested) {
        if (requested || !saved_) Request(save);
        if (inactive_) return false;
        inactive_ = true;
        return true;
    }

    bool Resume() {
        const bool wasInactive = inactive_;
        inactive_ = saved_ = false;
        return wasInactive;
    }

    // A desktop window may lose focus and minimize without a matching app
    // lifecycle event. Save once, but never suspend the SDL event/render loop.
    template<class Save>
    void LoseFocus(Save save) {
        if (!saved_) Request(save);
    }

    void GainFocus() {
        if (!inactive_) saved_ = false;
    }

private:
    bool inactive_{};
    bool saved_{};
};

} // namespace pal4::sdl_game
