#include "rmlui_combat_actor_visuals.h"

#include "sdl_player_platform.h"
#include "vulkan_render_device.h"
#include "../../ui/rmlui/rmlui_combat_actor_overlay.h"
#include "core/combat/system_owner.h"
#include "core/effects/render_backend.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
std::array<float,2> CombatActorRmlCoordinates(SdlPlayerPlatform& platform,const std::array<float,2>& point) {
    const auto missing=std::numeric_limits<float>::max();
    if(point[0]==missing || point[1]==missing)return {missing,missing};
    const auto viewport=ProjectionViewport(platform.Backend().device());
    if(!viewport.extent.width || !viewport.extent.height)
        throw std::logic_error("Combat overlay requires live scene and UI extents");
    // Projection is in physical viewport pixels, as is the responsive Rml
    // overlay. Only account for a viewport origin; do not rescale to 800x600.
    return {point[0]+static_cast<float>(viewport.offset.x),
            point[1]+static_cast<float>(viewport.offset.y)};
}
std::unique_ptr<::ChapterCombatActorVisualEvents> CreateRmlCombatActorVisualEvents(
    SdlPlayerPlatform& platform,std::string ui_assets,portable::UiReader reader,
    portable::ChapterCombatSystemOwner& system,portable::CombatStartOwner& start,
    portable::CombatMonsterStateEvents& monsters,portable::CombatPlayerStateEvents& players,
    NativeScriptEventRouter& router,portable::CombatCameraProvider& camera) {
    if(!reader)throw std::invalid_argument("Combat overlay requires original UI resources");
    auto view=rmlui::CreateDrawOverlayView(platform.UiContext(),std::move(ui_assets),std::move(reader),
        [&platform](const auto& submit){platform.UiFrames().Draw(submit);});
    auto overlay=sdl_game::CreateRmlCombatActorOverlay(system.Memory(),std::move(view));
    auto visuals=std::make_unique<::ChapterCombatActorVisualEvents>(system,start,nullptr,monsters,
        router,camera,platform.Backend().device(),std::move(overlay),
        [&platform](const auto& point){return CombatActorRmlCoordinates(platform,point);},false);
    visuals->BindPlayerEvents(players);
    return visuals;
}
}
