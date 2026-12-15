#pragma once
#include "ui/game/system_menu_view.h"
#include "ui/game/dialog_assets.h"
#include <memory>
#include "ui/game/ui_sound_event.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::SystemMenuView> CreateSystemMenuView(Rml::Context&,std::string,portable::UiReader,std::function<void()> activated={});
std::shared_ptr<portable::SystemMenuView> CreateSystemMenuView(Rml::Context&,std::string,portable::UiReader,std::function<void()>,std::function<void(SoundEvent)>);
}
