#pragma once
#include "ui/game/introduction_view.h"
#include "ui/game/dialog_assets.h"
#include <memory>
namespace Rml {class Context;}
namespace pal4::rmlui {
std::unique_ptr<portable::IntroductionView> CreateIntroductionView(Rml::Context&,std::string root,portable::UiReader);
}
