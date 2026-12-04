#pragma once
#include "core/scene/scene.h"
#include <cstdint>
#include <vector>

namespace pal4::portable {
// Original material visitation, including aliases, feeds the shared game's
// AddUVAnimToList callback. Returned identities use the source's zero-based IDs.
std::vector<std::uint32_t> BuildUvMaterialList(const UvMaterialBindings&);
}
