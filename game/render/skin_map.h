#pragma once
#include "render/skin_mip.h"
#include <memory>
#include <rw.h>

namespace pal4::portable::skin {
inline std::shared_ptr<rw::Texture> load(std::span<const std::byte> data,unsigned maxEdge=1024)noexcept try{
    const auto mip=selectMip(data,maxEdge);
    if(!mip.width)return {};
    auto destroy=[](auto* p){if(p)p->destroy();};
    std::unique_ptr<rw::Raster,decltype(destroy)> raster(rw::Raster::create(
        int(mip.width),int(mip.height),32,int(rw::Raster::TEXTURE)|rw::Raster::C8888),destroy);
    if(!raster || !raster->pixels || raster->stride<int(mip.width*4))return {};
    for(unsigned y=0;y<mip.height;++y){
        auto* dest=raster->pixels+std::size_t(y)*raster->stride;
        const auto* src=reinterpret_cast<const std::uint8_t*>(mip.pixels.data())+std::size_t(y)*mip.width*4;
        for(unsigned x=0;x<mip.width;++x,src+=4,dest+=4){
            dest[0]=src[2];dest[1]=src[1];dest[2]=src[0];dest[3]=src[3];
        }
    }
    auto* texture=rw::Texture::create(raster.get());
    if(!texture)return {};
    raster.release();
    std::shared_ptr<rw::Texture> out(texture,destroy);
    out->setFilter(rw::Texture::LINEAR);
    out->setAddressU(rw::Texture::WRAP);out->setAddressV(rw::Texture::WRAP);
    return out;
}catch(...){return {};}
}
