#pragma once
#include "ui/game/ui_sound_event.h"
#include "ui/game/dialog_assets.h"
#include "core/base/system_overlay_view.h"
#include <memory>
namespace Rml {class Context;}
namespace pal4::rmlui {
std::unique_ptr<portable::SystemOverlayView> CreateSystemOverlayView(Rml::Context&,std::string root,portable::UiReader,std::function<void(SoundEvent)> feedback={});
}
