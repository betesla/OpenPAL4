#pragma once
#include "core/scene/scene.h"
namespace rw {struct Raster;}
namespace pal4::graphics {
// Owning result or null when capabilities/storage require the existing RGBA path.
rw::Raster* TryCreateCompressedRaster(const portable::Texture&);
// Preserve authored lower levels on devices without native block support.
rw::Raster* TryCreateAuthoredRgbaRaster(const portable::Texture&);
}
