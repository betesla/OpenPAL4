#pragma once
#include "ui/game/poetry_view.h"
#include <memory>
#include <string>
namespace Rml { class Context; }
namespace pal4::rmlui {
std::shared_ptr<portable::PoetryView> CreatePoetryView(Rml::Context&, std::string asset_root, unsigned index);
}
