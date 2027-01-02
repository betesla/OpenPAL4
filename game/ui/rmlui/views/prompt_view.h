#pragma once
#include "ui/game/prompt_view.h"
#include "ui/game/dialog_assets.h"
#include "ui/game/ui_sound_event.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::PromptView> CreateSkipPromptView(Rml::Context&,std::string root,
    portable::UiReader,std::function<std::uint64_t()> activate);
std::shared_ptr<portable::PromptView> CreatePromptView(Rml::Context&,std::string root,
    portable::UiReader,portable::PromptKind,std::function<std::uint64_t()> activate);
std::shared_ptr<portable::PromptView> CreatePromptView(Rml::Context&,std::string,
    portable::UiReader,portable::PromptKind,std::function<std::uint64_t()>,std::function<void(SoundEvent)>);
}
