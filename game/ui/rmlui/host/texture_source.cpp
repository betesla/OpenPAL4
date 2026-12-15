#include "ui/rmlui/host/texture_source.h"
#include <RmlUi/Core.h>
namespace pal4::rmlui {
std::optional<OriginalImagePixels> ReadUiTexture(const portable::UiReader& reader,const std::string& source){
        if(source.starts_with("pal4-ui:")){
            return ReadOriginalImage(reader,source);
        }
        Rml::String bytes;if(!Rml::GetFileInterface()->LoadFile(source,bytes) || bytes.size()<18)return {};
        const auto* b=reinterpret_cast<const unsigned char*>(bytes.data());
        // Converter emits uncompressed, truecolor 32-bit TGA sprites. Reject
        // unsupported formats rather than guessing channel order or orientation.
        const unsigned width=b[12]+256u*b[13],height=b[14]+256u*b[15];
        const std::size_t start=18u+b[0],size=std::size_t(width)*height*4;
        if(b[1]!=0 || b[2]!=2 || b[16]!=32 || !width || !height || width>16384 || height>16384 || start>bytes.size() || size>bytes.size()-start)return {};
        std::vector<Rml::byte> rgba(size);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            const unsigned sy=(b[17]&32)?y:height-1-y,sx=(b[17]&16)?width-1-x:x;
            const auto* pixel=b+start+(std::size_t(sy)*width+sx)*4;auto* out=rgba.data()+(std::size_t(y)*width+x)*4;
            out[0]=Rml::byte((unsigned(pixel[2])*pixel[3]+127)/255);out[1]=Rml::byte((unsigned(pixel[1])*pixel[3]+127)/255);out[2]=Rml::byte((unsigned(pixel[0])*pixel[3]+127)/255);out[3]=pixel[3];
        }
        return OriginalImagePixels{width,height,std::move(rgba)};
}
}
