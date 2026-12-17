#pragma once
#include <exception>

namespace pal4::portable {
// The display was withdrawn after the event pump, before the renderer
// acquired a frame. No draw commands or game-state updates should be replayed.
struct FrameDeferred final : std::exception {
    const char* what() const noexcept override { return "display frame deferred"; }
};
}
