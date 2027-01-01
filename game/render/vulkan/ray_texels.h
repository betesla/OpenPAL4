#pragma once
#include "render/vulkan/ray_materials.h"
#include <rw.h>
namespace pal4::vulkan::ray {
inline Texels texels(rw::Texture* texture)noexcept{
    if(!texture)return {};
    const auto* r=texture->raster;
    if(!r || r->depth!=32 || r->format!=rw::Raster::C8888 ||
       (r->privateFlags&rw::Raster::PRIVATELOCK_WRITE))return {};
    return {r->pixels,r->width,r->height,r->stride,texture->getAddressU()==rw::Texture::WRAP,
            texture->getAddressV()==rw::Texture::WRAP};
}
}
