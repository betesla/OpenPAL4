#pragma once
#include "ui/game/ui_sound_event.h"
#include "ui/game/popup_menu_view.h"
#include "ui/game/dialog_assets.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::PopupMenuView> CreatePopupMenuView(Rml::Context&,std::string assets,portable::UiReader,std::function<void()> activated);
std::shared_ptr<portable::PopupMenuView> CreatePopupMenuView(Rml::Context&,std::string assets,portable::UiReader,std::function<void()> activated,std::function<void(SoundEvent)> feedback);
}
