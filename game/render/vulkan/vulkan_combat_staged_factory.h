#pragma once
#include "../../ui/rmlui/rmlui_combat_staged_services.h"
#include "ui/game/dialog_assets.h"
namespace pal4::vulkan {
class SdlPlayerPlatform;
// The caller supplies a session factory that binds all remaining real UI owners.
pal4::sdl_game::RmlCombatStagedBindings CreateVulkanCombatStagedBindings(
    SdlPlayerPlatform&,pal4::sdl_game::RmlCombatRuntimeSlot&,std::string assets,portable::UiReader,
    std::function<std::unique_ptr<pal4::sdl_game::RmlCombatSession>(
        pal4::sdl_game::ChapterCombatStagedContext,std::function<pal4::sdl_game::ChapterCombatLiveBattle*()>)>);
}
