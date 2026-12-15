#include "vulkan_combat_staged_factory.h"
#include "rmlui_combat_actor_visuals.h"
#include "../../app/combat/platform.h"
#include "../../ui/rmlui/rmlui_combat_session.h"
#include "core/combat/combat_actor_start_factory.h"
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
pal4::sdl_game::RmlCombatStagedBindings CreateVulkanCombatStagedBindings(
    SdlPlayerPlatform& platform,pal4::sdl_game::RmlCombatRuntimeSlot& runtime,std::string assets,portable::UiReader reader,
    std::function<std::unique_ptr<pal4::sdl_game::RmlCombatSession>(
        pal4::sdl_game::ChapterCombatStagedContext,std::function<pal4::sdl_game::ChapterCombatLiveBattle*()>)> session){
    if(!reader || !session)throw std::invalid_argument("Vulkan Combat requires original UI and live session factories");
    return {&runtime,[&platform,assets=std::move(assets),reader=std::move(reader)](auto context){
        auto& in=context.inputs;
        return CreateRmlCombatActorVisualEvents(platform,assets,reader,in.system,context.start,
            context.actors.MonsterEvents(),in.player_events,in.router,in.camera);
    },std::move(session)};
}
}
