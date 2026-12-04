#pragma once
#include "core/scene/scene.h"
#include <memory>
namespace rw {struct Texture;}
namespace pal4::graphics {
// Internal librw texture upload shared by static and dynamic consumers. The
// returned reference owns its Raster and must be released through destroy().
rw::Texture* CreateTexture(const portable::Texture&);
}
