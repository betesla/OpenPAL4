#pragma once
#include "ui/game/slot_list_view.h"
#include "ui/game/dialog_assets.h"
#include "ui/game/ui_sound_event.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
class Session;
std::shared_ptr<portable::SlotListView> CreateSlotListView(Rml::Context&,std::string root,portable::UiReader,std::function<void()> activated={},portable::SlotListKind kind=portable::SlotListKind::load);
std::shared_ptr<portable::SlotListView> CreateSlotListView(Rml::Context&,std::string,portable::UiReader,std::function<void()>,portable::SlotListKind,std::function<void(SoundEvent)>);
// Borrowed document panel: the caller opens/closes and presents the system page.
std::shared_ptr<portable::SlotListView> CreateSystemSlotListPanel(Rml::Context&,Session&,std::string root,portable::UiReader,std::function<void(unsigned)> command);
std::shared_ptr<portable::SlotListView> CreateSystemSlotListPanel(Rml::Context&,Session&,std::string,portable::UiReader,std::function<void(unsigned)>,std::function<void(SoundEvent)>);
}
