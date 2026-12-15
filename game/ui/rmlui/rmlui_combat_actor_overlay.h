#pragma once

#include "../../app/combat/combat_actor_overlay.h"
#include <memory>

namespace pal4::portable {class DrawOverlayView;class ObjectMemory;}
namespace pal4::sdl_game {

// Dispatches the original activity queue into an immediate Rml overlay batch.
// The memory domain outlives this provider and its queues.
std::unique_ptr<ICombatActorOverlay> CreateRmlCombatActorOverlay(portable::ObjectMemory&,
    std::shared_ptr<portable::DrawOverlayView>, bool source_canvas = false);
}
