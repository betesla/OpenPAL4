#pragma once
#include "ui/game/dialogue_view.h"
#include "ui/game/dialog_assets.h"
#include <memory>
namespace Rml {class Context;}
namespace pal4::rmlui {
// Requires a renderer which resolves OriginalImageUri via the same UiReader.
std::unique_ptr<portable::DialogueView> CreateDialogueView(Rml::Context&,std::string asset_root,portable::UiReader);
}
