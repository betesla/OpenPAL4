#pragma once

#include <RmlUi/Core/FontEngineInterface.h>
#include <memory>

namespace pal4::rmlui::detail {
std::unique_ptr<Rml::FontEngineInterface> CreateUiFontEngine();
}
