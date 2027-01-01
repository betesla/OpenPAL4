#pragma once
#include "ui/game/draw_overlay_view.h"
#include "ui/game/dialog_assets.h"
#include <functional>
#include <memory>
#include <string>
#include <string_view>
namespace Rml {class Context;}
namespace pal4::rmlui {
inline bool IsBattleFeedbackSprite(std::string_view set,std::string_view name){
    return set=="zi0" && (name=="mianyi" || name=="luokong" || name=="fangji");
}
inline bool IsBattleResultSprite(std::string_view set,std::string_view name){
    return set=="zi0" && (name=="zhangdoushengli" || name=="zhangdoushibai" ||
        name=="tedeng2" || name=="yideng2" || name=="erdeng2" || name=="sandeng2");
}
// Board overlays pass an explicit uniform design-to-screen scale to Text.
// Applying the source font's independent X/Y viewport scaling again would
// stretch the glyphs and double-scale them on high-resolution displays.
enum class BitmapSizing { source_auto, explicit_scale };
// Platform callback establishes/restores device state around RmlUi geometry.
// The context, assets and platform host outlive the returned view.
std::shared_ptr<portable::DrawOverlayView> CreateDrawOverlayView(Rml::Context&,std::string asset_root,
    portable::UiReader,std::function<void(const std::function<void()>&)> submit,
    BitmapSizing sizing=BitmapSizing::source_auto);
}
