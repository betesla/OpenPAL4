#include "../../ui/rmlui/views/font_effects.h"
#include <RmlUi/Core/FontGlyph.h>
#include <array>
#include <iostream>
#include <stdexcept>
namespace {void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}}
int main()try{
    const std::array<Rml::byte,6> mask{255,128,255,0,255,128};
    Rml::FontGlyph glyph;glyph.bitmap_data=mask.data();glyph.bitmap_dimensions={2,3};
    auto effect=pal4::rmlui::detail::MakeVerticalGradientFontEffect({240,60,30,255},{80,10,20,255});
    Check(effect->HasUniqueTexture()&&effect->GetLayer()==Rml::FontEffect::Layer::Front,"gradient must overlay shaped text");
    Check(pal4::rmlui::detail::ReplacesGlyphFill(*effect),"gradient must replace the solid fill");
    Rml::Vector2i origin{},size{2,3};Check(effect->GetGlyphMetrics(origin,size,glyph)&&size==Rml::Vector2i{2,3}&&origin==Rml::Vector2i{},"gradient changed glyph placement");
    std::array<Rml::byte,36> pixels;pixels.fill(77);effect->GenerateGlyphTexture(pixels.data(),size,12,glyph);
    Check(pixels[0]==240&&pixels[1]==60&&pixels[2]==30&&pixels[3]==255,"top color lost");
    Check(pixels[24]==80&&pixels[25]==10&&pixels[26]==20&&pixels[27]==255,"bottom color lost");
    Check(pixels[7]==128&&pixels[4]<=128&&pixels[5]<=128&&pixels[6]<=128,"antialias coverage is not premultiplied");
    Check(pixels[16]==0&&pixels[17]==0&&pixels[18]==0&&pixels[19]==0,"transparent glyph pixels contain color");
    for(unsigned row=0;row<3;++row)for(unsigned i=8;i<12;++i)Check(pixels[row*12+i]==77,"effect overwrote adjacent atlas space");
    // The gradient must preserve the entire antialiasing ramp, including
    // low coverage pixels at small font sizes.
    std::array<Rml::byte,256> coverage{};
    for(unsigned i=0;i<coverage.size();++i)coverage[i]=static_cast<Rml::byte>(i);
    glyph.bitmap_data=coverage.data();glyph.bitmap_dimensions={256,1};
    std::array<Rml::byte,1024> rowPixels{};
    effect->GenerateGlyphTexture(rowPixels.data(),{256,1},1024,glyph);
    for(unsigned i=0;i<coverage.size();++i)
        Check(rowPixels[i*4+3]==i && coverage[i]==i,"gradient changed glyph coverage");
    // A solid pixel must stay inside its original bounds with no halo.
    const std::array<Rml::byte,9> dot{0,0,0,0,255,0,0,0,0};
    glyph.bitmap_data=dot.data();glyph.bitmap_dimensions={3,3};glyph.advance=25;
    origin={2,1};size={3,3};
    Check(effect->GetGlyphMetrics(origin,size,glyph)&&origin==Rml::Vector2i{2,1}&&
          size==Rml::Vector2i{3,3}&&glyph.advance==25,"gradient expanded glyph bounds");
    std::array<Rml::byte,36> dotPixels{};
    effect->GenerateGlyphTexture(dotPixels.data(),size,12,glyph);
    for(unsigned i=0;i<dot.size();++i)
        Check(dotPixels[i*4+3]==dot[i],"gradient expanded glyph strokes");
    // A highlight occupies each glyph's upper half; the lower ink remains dark.
    const std::array<Rml::byte,5> opaque{255,255,255,255,255};
    glyph.bitmap_data=opaque.data();glyph.bitmap_dimensions={1,5};
    auto highlighted=pal4::rmlui::detail::MakeVerticalGradientFontEffect({255,200,40,255},{5,0,0,255},{240,60,0,255},.25f,.5f);
    std::array<Rml::byte,20> ink{};highlighted->GenerateGlyphTexture(ink.data(),{1,5},4,glyph);
    Check(ink[0]==255&&ink[1]==200&&ink[4]==240&&ink[5]==60,"upper glyph highlight colours lost");
    for(unsigned row=2;row<5;++row)Check(ink[row*4]==5&&ink[row*4+1]==0&&ink[row*4+3]==255,"highlight leaked into lower ink");
    bool rejected=false;try{(void)pal4::rmlui::detail::MakeVerticalGradientFontEffect({},{},{},.7f,.3f);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected,"unordered gradient stops accepted");
    std::cout<<"PASS font gradient placement, endpoint colors, premultiplied alpha and atlas stride\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
