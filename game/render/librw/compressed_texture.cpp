#include "compressed_texture.h"
#include "core/resources/texture_blocks.h"
#include "core/effects/dds_texture.h"
#include <cstring>
#include <rw.h>
#include <algorithm>
#include <memory>
#include <stdexcept>
namespace pal4::graphics {
namespace {
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
template<class T>struct Destroy {void operator()(T* p)const{if(p)p->destroy();}};
template<class T>using Owner=std::unique_ptr<T,Destroy<T>>;
}
rw::Raster* TryCreateCompressedRaster(const portable::Texture& source){
    if(!source.blocks)return nullptr;
    const auto& blocks=*source.blocks;const int type=int(blocks.compression);
    Check(type==1||type==3||type==5,"librw: invalid block compression");
    unsigned maximum=1;for(auto dimension=std::max(source.width,source.height);dimension>1;dimension>>=1)++maximum;
    Check(!blocks.levels.empty()&&blocks.levels.size()<=maximum,"librw: invalid block mip count");
    unsigned width=source.width,height=source.height;
    for(const auto& level:blocks.levels){
        Check(level.size()==std::size_t((width+3)/4)*((height+3)/4)*(type==1?8:16),"librw: invalid block mip storage");width=std::max(1u,width/2);height=std::max(1u,height/2);
    }
    const bool mipmaps=portable::TextureUsesMipmaps(source.filter);
    // Upstream's DXT stride arithmetic requires a block-aligned power-of-two
    // base. Other chains use RGBA; authored lower levels are preserved there.
    const auto power=[](unsigned value){return value>=4 && (value&(value-1))==0;};
    if(!rw::gl3::gl3Caps.dxtSupported || !power(source.width)||!power(source.height) || (mipmaps && blocks.levels.size()!=maximum))return nullptr;
    const unsigned levels=mipmaps?maximum:1;const int format=int(rw::Raster::TEXTURE)|rw::Raster::C8888|rw::Raster::DONTALLOCATE|(mipmaps?int(rw::Raster::MIPMAP):0);
    Owner<rw::Raster> raster(rw::Raster::create(source.width,source.height,32,format));Check(bool(raster),"librw: compressed Raster allocation failed");
    rw::gl3::allocateDXT(raster.get(),type,levels,source.alpha);Check(glGetError()==GL_NO_ERROR,"librw: compressed storage allocation failed");width=source.width;height=source.height;
    for(unsigned level=0;level<levels;++level){
        auto* data=raster->lock(level,rw::Raster::LOCKWRITE|rw::Raster::LOCKNOFETCH);Check(data!=nullptr,"librw: compressed Raster lock failed");
        // The public flip API has a mutable source parameter. Lend a temporary
        // copy; immutable CPK bytes survive uploads/context reconstruction.
        auto original=blocks.levels[level];rw::flipDXT(type,data,original.data(),width,height);raster->unlock(level);
        Check(glGetError()==GL_NO_ERROR,"librw: compressed texture upload failed");width=std::max(1u,width/2);height=std::max(1u,height/2);
    }
    return raster.release();
}
rw::Raster* TryCreateAuthoredRgbaRaster(const portable::Texture& source){
    if(!source.blocks || !portable::TextureUsesMipmaps(source.filter) || source.blocks->levels.size()<=1)return nullptr;
    Owner<rw::Raster> raster(rw::Raster::create(source.width,source.height,32,int(rw::Raster::TEXTURE)|rw::Raster::C8888|rw::Raster::MIPMAP));Check(bool(raster),"librw: authored RGBA Raster allocation failed");
    unsigned width=source.width,height=source.height;
    for(std::size_t level=0;level<source.blocks->levels.size();++level){
        const auto pixels=level==0?source.rgba:portable::DecodeTextureBlockLevel(source,level);
        Owner<rw::Image> image(rw::Image::create(width,height,32));Check(bool(image),"librw: authored RGBA Image allocation failed");image->allocate();Check(image->pixels!=nullptr,"librw: authored RGBA pixels allocation failed");
        for(unsigned row=0;row<height;++row)std::memcpy(image->pixels+row*image->stride,pixels.data()+std::size_t(row)*width*4,std::size_t(width)*4);
        Check(raster->lock(level,rw::Raster::LOCKWRITE|rw::Raster::LOCKNOFETCH)!=nullptr,"librw: authored RGBA Raster lock failed");
        const auto uploaded=raster->setFromImage(image.get());raster->unlock(level);Check(uploaded!=0&&glGetError()==GL_NO_ERROR,"librw: authored RGBA mip upload failed");
        width=std::max(1u,width/2);height=std::max(1u,height/2);
    }
    // Upstream allocates a full chain for MIPMAP. Clamp a valid partial source
    // to its authored levels; do not expose the remaining uninitialized levels.
    const auto levels=static_cast<GLint>(source.blocks->levels.size());
    const auto clamp=[&]{using namespace rw;using namespace rw::gl3;auto* native=GETGL3RASTEREXT(raster.get());GLint previous{};glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);glBindTexture(GL_TEXTURE_2D,native->texid);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,levels-1);glBindTexture(GL_TEXTURE_2D,previous);native->numLevels=static_cast<rw::int8>(levels);native->hasAlpha=source.alpha;};clamp();
    Check(glGetError()==GL_NO_ERROR,"librw: authored RGBA mip clamp failed");return raster.release();
}

}
