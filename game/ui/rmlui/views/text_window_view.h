#pragma once
#include "ui/game/text_window_view.h"
#include <memory>
namespace Rml {class Context;}
namespace pal4::rmlui {
using TextWindowClose=std::function<bool(std::uint64_t generation,std::uint64_t id)>;
std::unique_ptr<portable::TextWindowView> CreateTextWindowView(Rml::Context&,std::string asset_root,
    portable::UiReader,TextWindowClose);
}
