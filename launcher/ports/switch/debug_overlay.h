#pragma once
#include "debug_state.h"
#include <memory>
union SDL_Event;
namespace pal4::sdl_game { class Controller; struct SemanticGamepadFrame; }
namespace pal4::vulkan { class Host; }

namespace pal4::switch_game {
// The renderer and input both live on the SDL game thread. The only datum
// crossing from the presentation worker is its successful-present counter.
class DebugOverlay {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit DebugOverlay(LauncherSettings settings);
    ~DebugOverlay();
    bool Handle(const SDL_Event&);
    void Filter(const sdl_game::Controller&,sdl_game::SemanticGamepadFrame&);
    void Draw(vulkan::Host&,int width,int height,bool playable,bool feedback);
    bool DebugEnabled() const;
    portable::PartyDebugActions Take();
    void Reset();
};
}
