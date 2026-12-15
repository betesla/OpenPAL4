#pragma once
#include "ui/game/dialog_assets.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace pal4 {
class INativeUiPresentation;
class NativeGameDatabase;
class NativeEventHandlerArray;

// Media and music remain services owned by the application. No script wait or
// UI-library object crosses this boundary. All callbacks are synchronous.
struct NativeMenuMovieServices {
    std::function<void(std::string_view)> open;
    std::function<void()> close;
    std::function<void()> toggle_pause;
    std::function<void(float)> stop_music;
    std::function<void(std::string_view, float, std::uint32_t)> fade_music;
};

class NativeMoviePresentation final {
    class State;
    std::shared_ptr<State> state_;
public:
    NativeMoviePresentation(INativeUiPresentation&, const NativeGameDatabase&,
        NativeEventHandlerArray&, portable::UiReader, std::function<std::uint32_t()> unlock_mask,
        NativeMenuMovieServices, std::function<void()> close);
    ~NativeMoviePresentation();
    void SetVisible(bool);
    void PlaybackFinished();
    std::uint32_t FrameAddress() const noexcept;
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t, std::uint32_t);
    std::uint8_t Predicate(std::uint32_t, std::uint32_t, std::uint32_t);
};
}
