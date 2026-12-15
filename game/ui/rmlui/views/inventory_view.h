#pragma once
#include "ui/game/inventory_view.h"
#include <memory>
#include "ui/game/ui_sound_event.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
// Shared source-layout Equipment view, bound by NativeEquipmentViewBinding.
// Game actions and preview/stat ownership remain in the original controllers.
std::shared_ptr<portable::InventoryPageView> CreateEquipmentView(Rml::Context&,std::string root,portable::UiReader,std::function<void()> activated={});
std::shared_ptr<portable::InventoryPageView> CreateEquipmentView(Rml::Context&,std::string,portable::UiReader,std::function<void()>,std::function<void(SoundEvent)>);
}
