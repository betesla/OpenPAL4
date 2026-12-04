#pragma once
#include "core/effects/shadow_projection.h"
namespace rw {struct Raster;}
namespace pal4::graphics {
portable::ShadowProjectionStats RenderLibrwShadowProjection(rw::Raster&,
    const portable::ShadowProjectionInput&,const portable::ShadowProjectionQuery&);
}
