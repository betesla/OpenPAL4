#pragma once
#include "core/scene/scene.h"
#include <span>

namespace pal4::portable {
// Slots match GameWorldObject: world/trans/clip/clipNA/water/sky.
using WorldMaterialModes=std::array<std::uint32_t,6>;
WorldMaterialModes ReadWorldMaterialModes(std::optional<std::span<const std::uint8_t>>);
// Reuses the shared original material callback. Only material diffuse texture
// references are traversed; independent lightmap-only textures retain their mode.
void PrepareWorldTextureFiltering(Scene&,std::uint32_t mode);
}
