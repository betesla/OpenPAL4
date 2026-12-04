#pragma once
#include "core/effects/render_texture.h"
namespace rw {struct Raster;}
namespace pal4::graphics {
// Internal color transfer only. Device/context ownership and idle-frame guards
// remain with the owning RenderTexture facade.
portable::RenderTexturePixels CaptureTexturePixels(rw::Raster&,const portable::RenderTextureOptions&);
void RestoreTexturePixels(rw::Raster&,const portable::RenderTextureOptions&,const portable::RenderTexturePixels&);
}
