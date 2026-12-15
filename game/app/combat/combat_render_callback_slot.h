#pragma once
#include "combat_pointer_dispatch.h"
#include "combat_callback_slot.h"

namespace pal4::sdl_game {
// The pointer hook must be constructed before and destroyed after the slot.
class SdlCombatPointerStorage {
protected:
    SdlCombatPointerStorage(SDL_Window* window, bool widescreen) : sdl_pointer_(window, widescreen) {}
    SdlCombatPointerCommandDispatchHook sdl_pointer_;
};
class SdlCombatRenderCallbackSlot final : private SdlCombatPointerStorage, public CombatCallbackSlot {
public:
    SdlCombatRenderCallbackSlot(portable::ChapterCombatSystemOwner& system, SDL_Window* window, bool widescreen=false)
        : SdlCombatPointerStorage(window, widescreen), CombatCallbackSlot(system, sdl_pointer_), window_(window) {}
    bool Uses(const portable::ChapterCombatSystemOwner& system, SDL_Window* window) const noexcept {
        return CombatCallbackSlot::Uses(system) && window_ == window;
    }
    void ObserveEvent(const SDL_Event& event) noexcept { sdl_pointer_.ObserveEvent(event); }
    std::optional<std::uint32_t> DispatchPending(const portable::CombatCameraProvider& camera) {
        return sdl_pointer_.DispatchPending(camera);
    }
private:
    SDL_Window* window_;
};
}
