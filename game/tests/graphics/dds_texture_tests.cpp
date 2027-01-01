#include "core/effects/dds_texture.h"
#include "core/resources/texture_blocks.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("DDS texture contract failed");}
void Word(std::vector<std::uint8_t>& b,unsigned at,unsigned value){for(unsigned i=0;i<4;++i)b[at+i]=static_cast<std::uint8_t>(value>>(8*i));}
std::vector<std::uint8_t> Dds(unsigned format,unsigned bytes,unsigned w=2,unsigned h=2){std::vector<std::uint8_t> b(128+bytes);Word(b,0,0x20534444);Word(b,4,124);Word(b,12,h);Word(b,16,w);Word(b,76,32);Word(b,80,4);Word(b,84,format);return b;}
template<class F>void Reject(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}Check(failed);}
}
int main(){try{
    auto bc1=Dds(0x31545844,8);bc1[128]=0;bc1[129]=0xf8;auto image=DecodeDdsTexture(bc1);Check(image.width==2 && image.height==2 && !image.alpha);for(unsigned i=0;i<4;++i)Check(image.rgba[i*4]==255 && image.rgba[i*4+1]==0 && image.rgba[i*4+3]==255);
    auto bc2=Dds(0x33545844,16);for(unsigned i=0;i<8;++i)bc2[128+i]=0x88;bc2[137]=0xf8;image=DecodeDdsTexture(bc2);Check(image.alpha && image.rgba[0]==255 && image.rgba[3]==136);
    auto bc3=Dds(0x35545844,16);bc3[128]=255;bc3[137]=0xf8;image=DecodeDdsTexture(bc3);Check(!image.alpha && image.rgba[0]==255 && image.rgba[3]==255);
    // Both BC3 interpolation modes round fractional UNORM8 alpha rather
    // than dropping the last bit of faint additive particles.
    auto faint=Dds(0x35545844,16,4,4);
    faint[128]=2;faint[129]=0;faint[130]=2;faint[133]=2;
    image=DecodeDdsTexture(faint);
    Check(image.rgba[3]==2 && image.rgba[8*4+3]==2); // 12/7
    faint[128]=0;faint[129]=3;faint[130]=2|(6<<3);faint[133]=7;
    image=DecodeDdsTexture(faint);
    Check(image.rgba[3]==1 && image.rgba[7]==0 && image.rgba[8*4+3]==255); // 3/5 + endpoints
    // Reference BC3 sampler: all four RGB codes, both alpha ramps, and
    // independent halves of the 48-bit index stream.
    auto ramp=Dds(0x35545844,16,4,4);
    ramp[128]=255;
    for(unsigned offset:{130u,133u}){
        ramp[offset]=0x88;ramp[offset+1]=0xc6;ramp[offset+2]=0xfa;
    }
    // RGB565 endpoints black and (1,63,1); code 2 gives 2, not 3.
    ramp[138]=0xe1;ramp[139]=0x0f;
    for(unsigned j=0;j<4;++j)ramp[140+j]=0xe4;
    const unsigned red[]{0,8,2,5},green[]{0,255,80,175};
    const unsigned full[]{255,0,219,183,144,111,72,36};
    const unsigned short_ramp[]{0,255,48,96,159,207,0,255};
    for(auto expected:{full,short_ramp}){
        image=DecodeDdsTexture(ramp);
        for(unsigned i=0;i<16;++i){
            const auto* pixel=image.rgba.data()+i*4;
            Check(pixel[0]==red[i%4] && pixel[1]==green[i%4] &&
                  pixel[2]==red[i%4] && pixel[3]==expected[i%8]);
        }
        ramp[128]=0;ramp[129]=255;
    }
    auto partial=Dds(0x31545844,16,5,3);partial[129]=0xf8;partial[136]=0xe0;partial[137]=7;image=DecodeDdsTexture(partial);Check(image.rgba.size()==60 && image.rgba[16]==0 && image.rgba[17]==255 && image.rgba[56]==0 && image.rgba[57]==255);
    auto raw=Dds(0,4,1,1);Word(raw,80,0x41);Word(raw,88,32);Word(raw,92,0xff);Word(raw,96,0xff00);Word(raw,100,0xff0000);Word(raw,104,0xff000000);Word(raw,128,0x80402010);image=DecodeDdsTexture(raw);Check(image.rgba==std::vector<std::uint8_t>{16,32,64,128});
    Check(!image.blocks); // Uncompressed RGBA does not invent BC storage.
    auto mips=Dds(0x35545844,48,4,4);Word(mips,28,3);
    for(unsigned level=0;level<3;++level){const auto at=128+level*16;mips[at]=mips[at+1]=static_cast<std::uint8_t>(level==0?255u:256u>>level);mips[at+8]=mips[at+9]=255;}
    const auto retained=DecodeDdsTexture(mips);Check(retained.blocks&&retained.blocks->levels.size()==3&&retained.alpha);
    Check(DecodeTextureBlockLevel(retained,0)==retained.rgba);
    const auto lower=DecodeTextureBlockLevel(retained,1),last=DecodeTextureBlockLevel(retained,2);Check(lower.size()==16&&last.size()==4&&lower[3]==128&&last[3]==64);
    Reject([&]{DecodeTextureBlockLevel(retained,3);});auto missingMip=mips;missingMip.pop_back();Reject([&]{DecodeDdsTexture(missingMip);});Word(mips,28,4);Reject([&]{DecodeDdsTexture(mips);});
    // A valid rectangular 2688x5248 BC1 image is below the 64 MiB RGBA
    // budget even though it exceeds the former per-axis 4096 limit.
    {
        constexpr unsigned width=2688,height=5248;
        auto tall=Dds(0x31545844,(width/4)*(height/4)*8,width,height);
        auto decoded=DecodeDdsTexture(tall);
        Check(decoded.width==width && decoded.height==height && decoded.rgba.size()==std::size_t(width)*height*4 &&
              decoded.blocks && decoded.blocks->levels.size()==1 && decoded.rgba[3]==255 && decoded.rgba[decoded.rgba.size()-1]==255);
        tall.pop_back();Reject([&]{DecodeDdsTexture(tall);});
    }
    {   // Dimensions alone do not grant unbounded allocation.
        auto tooWide=Dds(0x31545844,0,8193,1);
        auto tooMany=Dds(0x31545844,0,8192,4096);
        Reject([&]{DecodeDdsTexture(tooWide);});Reject([&]{DecodeDdsTexture(tooMany);});
        auto cube=Dds(0x31545844,8);Word(cube,112,0x200);
        Reject([&]{DecodeDdsTexture(cube);});
        auto volume=Dds(0x31545844,8);Word(volume,24,2);
        Reject([&]{DecodeDdsTexture(volume);});
    }
    auto truncated=bc3;truncated.pop_back();Reject([&]{DecodeDdsTexture(truncated);});Word(bc3,84,0);Reject([&]{DecodeDdsTexture(bc3);});Word(bc1,112,0x200);Reject([&]{DecodeDdsTexture(bc1);});Word(raw,16,0);Reject([&]{DecodeDdsTexture(raw);});
    std::cout<<"DDS BC1/BC2/BC3, partial blocks, authored mip alpha, RGBA masks and truncation passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
