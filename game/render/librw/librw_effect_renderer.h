#pragma once
#include "core/effects/effect_renderer.h"
#include <memory>
namespace pal4::graphics {
std::unique_ptr<portable::EffectRenderer> CreateLibrwEffectRenderer();
}
