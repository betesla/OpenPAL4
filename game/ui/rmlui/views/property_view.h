#pragma once
#include "ui/game/property_view.h"
#include <memory>
#include "ui/game/ui_sound_event.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::PropertyView> CreatePropertyView(Rml::Context&,std::string root,portable::UiReader,std::function<void()> activated={});
std::shared_ptr<portable::PropertyView> CreatePropertyView(Rml::Context&,std::string,portable::UiReader,std::function<void()>,std::function<void(SoundEvent)>);
}
