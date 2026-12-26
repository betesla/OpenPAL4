#pragma once
#include <SDL.h>
#include <cstdint>
#include <filesystem>
#include <memory>

namespace pal4::sdl_game {
// Preserve Ctrl+F10 (game speed) and OS shortcuts. Esc belongs to the game
// unless a panel is currently open. Movie controls take only a long press.
inline bool DesktopPanelShortcut(SDL_Keycode key,Uint16 modifiers,bool open,bool movie) {
    return !movie && ((key==SDLK_F10 && !(modifiers&(KMOD_CTRL|KMOD_ALT|KMOD_GUI|KMOD_SHIFT))) ||
                      (open && key==SDLK_ESCAPE));
}

// A single game-thread panel per interactive desktop player. Hidden tests
// leave it disabled and never read or update the player's preferences.
class DesktopPanel {
public:
    DesktopPanel();
    ~DesktopPanel();
    DesktopPanel(const DesktopPanel&)=delete;
    DesktopPanel& operator=(const DesktopPanel&)=delete;
    void Enable(const std::filesystem::path& saveRoot);
    bool HandleEvent(const SDL_Event&, SDL_Window*);
    void Draw(int width,int height,SDL_Window*,bool feedbackOpen,bool playing);
    void PresentMovieSkip(std::uint64_t id);
    bool ConsumeMovieSkip(std::uint64_t id);
    void PresentStorySpeed(bool available);
    bool StorySpeedHeld() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
bool TakeDesktopFeedbackRequest() noexcept;
}
