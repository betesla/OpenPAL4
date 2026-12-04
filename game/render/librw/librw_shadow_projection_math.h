#pragma once
#include "core/effects/shadow_projection.h"
namespace pal4::graphics {
std::unique_ptr<portable::ShadowProjectionMath> CreateLibrwShadowProjectionMath();
}
