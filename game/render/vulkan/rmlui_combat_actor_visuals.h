#pragma once

#include "../../app/combat/actor_visual_events.h"
#include "ui/game/dialog_assets.h"
#include <string>

namespace pal4::vulkan {
class SdlPlayerPlatform;

// Convert viewport-relative projected pixels to the responsive Rml surface.
std::array<float,2> CombatActorRmlCoordinates(SdlPlayerPlatform&,const std::array<float,2>&);

// All encounter owners and the platform must outlive the returned event owner.
std::unique_ptr<::ChapterCombatActorVisualEvents> CreateRmlCombatActorVisualEvents(
    SdlPlayerPlatform&,std::string ui_assets,portable::UiReader,
    portable::ChapterCombatSystemOwner&,portable::CombatStartOwner&,
    portable::CombatMonsterStateEvents&,portable::CombatPlayerStateEvents&,
    NativeScriptEventRouter&,portable::CombatCameraProvider&);
}
