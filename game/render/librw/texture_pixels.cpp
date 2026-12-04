#include "texture_pixels.h"
#include <rw.h>
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace pal4::graphics {
namespace {
using rw::gl3::Gl3Raster;
// Raw temporary bindings are restored without touching librw's binding cache.
// No camera begin/getLTM is required for color transfer.
struct PixelReadScope {
    GLint read{},draw{},buffer{},alignment{},rowLength{},skipRows{},skipPixels{};
    GLuint temporary{};
    PixelReadScope(){
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&buffer);glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&rowLength);glGetIntegerv(GL_PACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&skipPixels);
        glGenFramebuffers(1,&temporary);glBindFramebuffer(GL_FRAMEBUFFER,temporary);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    }
    ~PixelReadScope(){
        glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glDeleteFramebuffers(1,&temporary);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,rowLength);
        glPixelStorei(GL_PACK_SKIP_ROWS,skipRows);glPixelStorei(GL_PACK_SKIP_PIXELS,skipPixels);
    }
};
struct PixelWriteScope {
    GLint texture{},buffer{},alignment{},rowLength{},skipRows{},skipPixels{};
    PixelWriteScope(){
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buffer);
        glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowLength);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    }
    ~PixelWriteScope(){
        glBindTexture(GL_TEXTURE_2D,texture);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,buffer);glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);
    }
};
std::size_t TargetBytes(const portable::RenderTextureOptions& options){
    if(options.width<=0||options.height<=0||static_cast<std::size_t>(options.width)>std::numeric_limits<std::size_t>::max()/4/static_cast<std::size_t>(options.height))
        throw std::logic_error("render texture color dimensions overflow");
    return static_cast<std::size_t>(options.width)*options.height*4;
}
}
portable::RenderTexturePixels CaptureTexturePixels(rw::Raster& raster,const portable::RenderTextureOptions& descriptor){
    portable::RenderTexturePixels out;out.options=descriptor;out.rgba.resize(TargetBytes(descriptor));
    {
        PixelReadScope scope;
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,GETGL3RASTEREXT(&raster)->texid,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("render texture capture framebuffer incomplete");
        glReadPixels(0,0,descriptor.width,descriptor.height,GL_RGBA,GL_UNSIGNED_BYTE,out.rgba.data());
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("render texture capture GL error");
    }
    const auto stride=static_cast<std::size_t>(descriptor.width)*4;
    for(int row=0;row<descriptor.height/2;++row)std::swap_ranges(out.rgba.begin()+row*stride,out.rgba.begin()+(row+1)*stride,out.rgba.begin()+(descriptor.height-1-row)*stride);
    return out;
}
void RestoreTexturePixels(rw::Raster& raster,const portable::RenderTextureOptions& descriptor,const portable::RenderTexturePixels& saved){
    if(saved.version!=1||saved.options!=descriptor||saved.rgba.size()!=TargetBytes(descriptor))throw std::logic_error("render texture color checkpoint layout differs");
    const bool rgb=descriptor.format==portable::RenderTextureFormat::rgb8;const std::size_t channels=rgb?3:4;
    std::vector<std::uint8_t> bottomUp(static_cast<std::size_t>(descriptor.width)*descriptor.height*channels);
    for(int y=0;y<descriptor.height;++y)for(int x=0;x<descriptor.width;++x){
        const auto source=(static_cast<std::size_t>(y)*descriptor.width+x)*4;
        if(rgb&&saved.rgba[source+3]!=255)throw std::logic_error("opaque render texture checkpoint contains alpha");
        const auto target=(static_cast<std::size_t>(descriptor.height-1-y)*descriptor.width+x)*channels;
        std::copy_n(saved.rgba.data()+source,channels,bottomUp.data()+target);
    }
    PixelWriteScope scope;glBindTexture(GL_TEXTURE_2D,GETGL3RASTEREXT(&raster)->texid);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,descriptor.width,descriptor.height,rgb?GL_RGB:GL_RGBA,GL_UNSIGNED_BYTE,bottomUp.data());
    if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("render texture restoration GL error");
}
}
