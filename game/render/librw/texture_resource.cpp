#include "texture_resource.h"
#if defined(RW_GL3)
#include "compressed_texture.h"
#endif
#include <rw.h>
#include <cstring>
#include <limits>
#include <stdexcept>
namespace pal4::graphics {
namespace {
template<class T> struct Destroy {void operator()(T* p)const{if(p)p->destroy();}};
template<class T> using Owner=std::unique_ptr<T,Destroy<T>>;
template<class T> T* Require(T* p,const char* error){if(!p)throw std::runtime_error(error);return p;}
}
rw::Texture* CreateTexture(const portable::Texture& source) {
    if(static_cast<unsigned>(source.filter)>static_cast<unsigned>(portable::TextureFilter::linear_mipmap_nearest))
        throw std::runtime_error("librw: invalid texture filter");
    constexpr auto limit=static_cast<std::size_t>(std::numeric_limits<rw::int32>::max());
    if(!source.width || !source.height || source.width>limit/4 ||
       source.height>limit/(static_cast<std::size_t>(source.width)*4) ||
       source.rgba.size()!=static_cast<std::size_t>(source.width)*source.height*4)
        throw std::runtime_error("librw: invalid RGBA texture storage");
    Owner<rw::Raster> raster;
#if defined(RW_GL3)
    raster.reset(TryCreateCompressedRaster(source));
    if(!raster)raster.reset(TryCreateAuthoredRgbaRaster(source));
#endif
    if(!raster){
        Owner<rw::Image> image(Require(rw::Image::create(source.width, source.height, 32), "librw bridge: Image allocation failed"));
        image->allocate();
        Require(image->pixels, "librw bridge: Image pixel allocation failed");
        for (std::size_t row = 0; row < source.height; ++row)
            std::memcpy(image->pixels + row * image->stride,
                        source.rgba.data() + row * source.width * 4, source.width * 4);

        // Explicit RGBA preserves source alpha storage even when every pixel is
        // opaque. Request mipmaps through librw rather than issuing any GL calls.
        int format = static_cast<int>(rw::Raster::TEXTURE) | rw::Raster::C8888;
#if defined(RW_GL3)
        if (portable::TextureUsesMipmaps(source.filter))
            format |= rw::Raster::MIPMAP | rw::Raster::AUTOMIPMAP;
#endif
        raster.reset(Require(rw::Raster::create(source.width, source.height, 32, format), "librw bridge: Raster allocation failed"));
        Require(raster->setFromImage(image.get()), "librw bridge: texture upload failed");
    }
    Owner<rw::Texture> texture(Require(rw::Texture::create(raster.get()), "librw bridge: Texture allocation failed"));
    raster.release(); // Texture owns the raster, without adding a raster ref.
    using F=portable::TextureFilter;
    switch(source.filter){
    case F::nearest:texture->setFilter(rw::Texture::NEAREST);break;
    case F::linear:texture->setFilter(rw::Texture::LINEAR);break;
    case F::nearest_mipmap_nearest:texture->setFilter(rw::Texture::MIPNEAREST);break;
    case F::nearest_mipmap_linear:texture->setFilter(rw::Texture::LINEARMIPNEAREST);break;
    case F::linear_mipmap_nearest:texture->setFilter(rw::Texture::MIPLINEAR);break;
    case F::trilinear:texture->setFilter(rw::Texture::LINEARMIPLINEAR);break;
    default:throw std::runtime_error("librw: invalid texture filter");
    }
    const auto address = source.address == portable::TextureAddress::clamp ? rw::Texture::CLAMP : rw::Texture::WRAP;
    texture->setAddressU(address);
    texture->setAddressV(address);
    return texture.release();
}

}
