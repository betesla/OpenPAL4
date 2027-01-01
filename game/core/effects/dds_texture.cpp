#include "core/effects/dds_texture.h"
#include "core/resources/texture_blocks.h"
#include <bcdec.h>
#include <array>
#include <algorithm>
#include <cstring>
#include <stdexcept>
namespace pal4::portable {
namespace {
unsigned Word(std::span<const std::uint8_t> b,std::size_t offset){unsigned v{};for(unsigned i=0;i<4;++i)v|=unsigned(b[offset+i])<<(8*i);return v;}
void Require(bool v,const char* error){if(!v)throw std::runtime_error(error);}
// Some original DDS assets are taller than 4096 yet remain below the existing
// 64 MiB RGBA budget. Bound axis AND total decoded pixels before allocation.
bool SupportedDimensions(unsigned w,unsigned h) noexcept {
    constexpr std::uint64_t maxPixels=64ull*1024*1024/4;
    return w && h && w<=8192 && h<=8192 && std::uint64_t(w)*h<=maxPixels;
}
// Reference PC BC3 sampler, measured with synthetic endpoint ramps.
// The low red codes differ by one from the ideal 1/3 interpolation.
// A one-code change is visible on the tail of an additive particle.
using Rgb=std::array<unsigned,3>;
constexpr Rgb Expand565(unsigned c){
    const auto r=c>>11,g=(c>>5)&63u,b=c&31u;
    return {(r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)};
}
constexpr Rgb Interpolate565(const Rgb& a,const Rgb& b){
    const auto five=[](unsigned x,unsigned y){return (2*(x>>3)+(y>>3))*22/8;};
    return {five(a[0],b[0]),(703*a[1]+321*b[1]+512)/1024,five(a[2],b[2])};
}
void DecodeBc3(const std::uint8_t* block,std::uint8_t* rgba){
    const unsigned a=block[0],b=block[1];
    // Fixed-point weights for the 8- and 6-value alpha ramps. Endpoints
    // and the two extra codes in the short ramp are always literal.
    constexpr unsigned full[]{289,578,892};
    constexpr unsigned short_ramp[]{385,770};
    const auto mix=[](unsigned x,unsigned y,unsigned w){return ((2048-w)*x+w*y+1024)/2048;};
    std::array<unsigned,8> alpha{a,b,0,0,0,0,0,255};
    const unsigned pairs=a>b?3u:2u;
    for(unsigned i=0;i<pairs;++i){
        const auto w=a>b?full[i]:short_ramp[i];
        alpha[2+i]=mix(a,b,w);
        alpha[1+2*pairs-i]=mix(b,a,w);
    }
    const auto c0=Expand565(block[8]|(unsigned(block[9])<<8));
    const auto c1=Expand565(block[10]|(unsigned(block[11])<<8));
    const Rgb colors[]{c0,c1,Interpolate565(c0,c1),Interpolate565(c1,c0)};
    for(unsigned group=0;group<2;++group){
        const auto* codes=block+2+3*group;
        unsigned bits=codes[0]|(unsigned(codes[1])<<8)|(unsigned(codes[2])<<16);
        unsigned indices=block[12+2*group]|(unsigned(block[13+2*group])<<8);
        for(unsigned i=0;i<8;++i,bits>>=3,indices>>=2,rgba+=4){
            const auto& rgb=colors[indices&3];
            for(unsigned k=0;k<3;++k)rgba[k]=static_cast<std::uint8_t>(rgb[k]);
            rgba[3]=static_cast<std::uint8_t>(alpha[bits&7]);
        }
    }
}
void DecodeBlock(const void* block,unsigned format,void* pixels){
    if(format==0x31545844)bcdec_bc1(block,pixels,16);
    else if(format==0x33545844)bcdec_bc2(block,pixels,16);
    else DecodeBc3(static_cast<const std::uint8_t*>(block),static_cast<std::uint8_t*>(pixels));
}
}
std::vector<std::uint8_t> DecodeTextureBlockLevel(const Texture& image,std::size_t level){
    Require(image.blocks && level<image.blocks->levels.size(),"missing DDS block level");
    Require(SupportedDimensions(image.width,image.height),"invalid DDS block dimensions");
    unsigned width=image.width,height=image.height;for(std::size_t i=0;i<level;++i){width=std::max(1u,width/2);height=std::max(1u,height/2);}
    const auto type=image.blocks->compression;Require(type==BlockCompression::bc1||type==BlockCompression::bc2||type==BlockCompression::bc3,"invalid DDS block format");
    const unsigned format=type==BlockCompression::bc1?0x31545844:type==BlockCompression::bc2?0x33545844:0x35545844;
    const unsigned block_bytes=type==BlockCompression::bc1?8:16,columns=(width+3)/4,rows=(height+3)/4;const auto& source=image.blocks->levels[level];
    Require(source.size()==std::size_t(columns)*rows*block_bytes,"invalid DDS block level storage");std::vector<std::uint8_t> result(std::size_t(width)*height*4);
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<columns;++x){
        std::array<std::uint32_t,16> decoded{};DecodeBlock(source.data()+(std::size_t(y)*columns+x)*block_bytes,format,decoded.data());const auto* pixels=reinterpret_cast<const std::uint8_t*>(decoded.data());
        for(unsigned row=0;row<4&&y*4+row<height;++row)for(unsigned col=0;col<4&&x*4+col<width;++col)std::memcpy(result.data()+(std::size_t(y*4+row)*width+x*4+col)*4,pixels+(row*4+col)*4,4);
    }
    return result;
}
Texture DecodeDdsTexture(std::span<const std::uint8_t> bytes){
    Require(bytes.size()>=128 && Word(bytes,0)==0x20534444 && Word(bytes,4)==124 && Word(bytes,76)==32,"invalid original DDS header");
    Texture image;image.original_dds=true;image.height=Word(bytes,12);image.width=Word(bytes,16);
    Require(SupportedDimensions(image.width,image.height) && Word(bytes,24)<=1 && (Word(bytes,112)&0x20fe00)==0,"unsupported DDS dimensions or cube/volume texture");
    const unsigned format=Word(bytes,84),flags=Word(bytes,80);
    if(flags&4){
        const unsigned block_bytes=format==0x31545844?8u:16u;
        Require(format==0x31545844 || format==0x33545844 || format==0x35545844,"unsupported original DDS compression");
        const unsigned columns=(image.width+3)/4,rows=(image.height+3)/4;
        Require(std::uint64_t(columns)*rows*block_bytes<=bytes.size()-128,"truncated DDS blocks");
        auto blocks=std::make_shared<TextureBlocks>();blocks->compression=format==0x31545844?BlockCompression::bc1:format==0x33545844?BlockCompression::bc2:BlockCompression::bc3;
        unsigned maximum=1;for(auto dimension=std::max(image.width,image.height);dimension>1;dimension>>=1)++maximum;
        const auto levels=std::max(1u,Word(bytes,28));Require(levels<=maximum,"invalid DDS mip count");std::size_t cursor=128;unsigned width=image.width,height=image.height;
        for(unsigned level=0;level<levels;++level){
            const auto size=std::size_t((width+3)/4)*((height+3)/4)*block_bytes;Require(cursor<=bytes.size()&&size<=bytes.size()-cursor,"truncated DDS mip blocks");
            blocks->levels.emplace_back(bytes.begin()+cursor,bytes.begin()+cursor+size);cursor+=size;width=std::max(1u,width/2);height=std::max(1u,height/2);
        }
        image.blocks=std::move(blocks);
        image.rgba=DecodeTextureBlockLevel(image,0);
    }else{
        image.rgba.resize(std::size_t(image.width)*image.height*4);
        Require((flags&0x40) && Word(bytes,88)==32,"unsupported uncompressed DDS pixels");
        const std::array<unsigned,4> masks{Word(bytes,92),Word(bytes,96),Word(bytes,100),Word(bytes,104)};
        std::array<unsigned,4> shifts{};
        for(unsigned c=0;c<4;++c){if(!masks[c]){Require(c==3,"missing DDS color mask");continue;}while(((masks[c]>>shifts[c])&1u)==0)++shifts[c];Require((masks[c]>>shifts[c])==255,"unsupported DDS color mask");}
        const std::size_t stride=(Word(bytes,8)&8)?Word(bytes,20):std::size_t(image.width)*4;
        Require(stride>=std::size_t(image.width)*4 && stride<=bytes.size()-128 && std::uint64_t(stride)*image.height<=bytes.size()-128,"truncated DDS rows");
        auto& pixels=image.rgba.Edit();
        for(unsigned y=0;y<image.height;++y)for(unsigned x=0;x<image.width;++x){const auto word=Word(bytes,128+y*stride+x*4);for(unsigned c=0;c<4;++c)pixels[(std::size_t(y)*image.width+x)*4+c]=masks[c]?std::uint8_t((word&masks[c])>>shifts[c]):255;}
    }
    for(std::size_t i=3;i<image.rgba.size();i+=4)if(image.rgba[i]!=255){image.alpha=true;break;}
    // Native storage can retain authored mip alpha that is absent in level 0.
    // Blending metadata must cover every retained level, not just the CPU preview.
    if(!image.alpha && image.blocks && image.blocks->levels.size()>1){
        for(std::size_t level=1;level<image.blocks->levels.size()&&!image.alpha;++level){
            const auto pixels=DecodeTextureBlockLevel(image,level);for(std::size_t p=3;p<pixels.size();p+=4)if(pixels[p]!=255){image.alpha=true;break;}
        }
    }
    return image;
}
}
