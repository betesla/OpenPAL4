#pragma once
#include "../../app/combat/staged_services.h"
#include <functional>

namespace pal4::sdl_game {
class ICombatActorVisualServices;
class RmlCombatSession;
class RmlCombatRuntimeSlot;
struct RmlCombatStagedBindings {
    RmlCombatRuntimeSlot* runtime{};
    // Factory returns the real visual owner with Player events already bound.
    std::function<std::unique_ptr<ICombatActorVisualServices>(ChapterCombatStagedContext)> createVisuals;
    std::function<std::unique_ptr<RmlCombatSession>(ChapterCombatStagedContext,
        std::function<ChapterCombatLiveBattle*()>)> createSession;
};
// Both factories must bind the real encounter and outlive all of its owners.
std::unique_ptr<IChapterCombatStagedServices> CreateRmlCombatStagedServices(
    ChapterCombatStagedContext,RmlCombatStagedBindings);
}
