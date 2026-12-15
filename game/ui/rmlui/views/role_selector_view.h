#pragma once
#include "ui/game/ui_sound_event.h"
#include "ui/game/role_selector_view.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::RoleSelectorView> CreateRoleSelectorView(Rml::Context&,std::string root,portable::UiReader,std::function<void()> activated={});
std::shared_ptr<portable::RoleSelectorView> CreateRoleSelectorView(Rml::Context&,std::string root,portable::UiReader,std::function<void()> activated,std::function<void(SoundEvent)> feedback);
}
