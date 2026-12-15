#pragma once
#include "ui/game/draw_overlay_view.h"
#include "ui/game/dialog_assets.h"
#include <functional>
#include <memory>
#include <string>
namespace Rml {class Context;}
namespace pal4::rmlui {
// Platform callback establishes/restores device state around RmlUi geometry.
// The context, assets and platform host outlive the returned view.
std::shared_ptr<portable::DrawOverlayView> CreateDrawOverlayView(Rml::Context&,std::string asset_root,
    portable::UiReader,std::function<void(const std::function<void()>&)> submit);
}
