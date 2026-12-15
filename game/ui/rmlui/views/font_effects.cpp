#include "font_effects.h"
#include <RmlUi/Core/PropertyDefinition.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::rmlui::detail {
namespace {
// A skin effect through RmlUi's public font API. Glyph shaping, rasterization,
// atlas ownership and outline dilation remain with RmlUi/FreeType.
class VerticalGradient final:public Rml::FontEffect {
    Rml::Colourb top_,bottom_,middle_;
    float middle_at_,bottom_at_;
public:
    VerticalGradient(Rml::Colourb top,Rml::Colourb bottom,Rml::Colourb middle,float middle_at,float bottom_at)
        :top_(top),bottom_(bottom),middle_(middle),middle_at_(middle_at),bottom_at_(bottom_at){
        if(!std::isfinite(middle_at)||!std::isfinite(bottom_at)||middle_at<0||bottom_at>1||middle_at>=bottom_at)
            throw std::invalid_argument("font gradient stops must satisfy 0 <= middle < bottom <= 1");
        SetLayer(Layer::Front);
    }
    bool HasUniqueTexture()const override{return true;}
    bool GetGlyphMetrics(Rml::Vector2i&,Rml::Vector2i& size,const Rml::FontGlyph& glyph)const override{
        return glyph.bitmap_data&&size.x>0&&size.y>0;
    }
    void GenerateGlyphTexture(Rml::byte* destination,Rml::Vector2i size,int stride,const Rml::FontGlyph& glyph)const override{
        if(!glyph.bitmap_data)return;
        const int width=std::min(size.x,glyph.bitmap_dimensions.x),height=std::min(size.y,glyph.bitmap_dimensions.y);
        const int channels=glyph.color_format==Rml::ColorFormat::RGBA8?4:1;
        for(int y=0;y<height;++y){
            const float position=float(y)/std::max(1,height-1);
            const bool first=middle_at_>0&&position<middle_at_;
            const auto& start=first||middle_at_==0?top_:middle_;
            const auto& end=first?middle_:bottom_;
            const float begin=first||middle_at_==0?0:middle_at_,finish=first?middle_at_:bottom_at_;
            const float amount=std::clamp((position-begin)/(finish-begin),0.f,1.f);
            const auto blend=[&](int a,int b){return int(std::lround(a+(b-a)*amount));};
            const int red=blend(start.red,end.red),green=blend(start.green,end.green),blue=blend(start.blue,end.blue),opacity=blend(start.alpha,end.alpha);
            for(int x=0;x<width;++x){
                const auto coverage=glyph.bitmap_data[(y*glyph.bitmap_dimensions.x+x)*channels+channels-1];
                const int alpha=(coverage*opacity+127)/255;
                auto* pixel=destination+y*stride+x*4;
                pixel[0]=Rml::byte((red*alpha+127)/255);pixel[1]=Rml::byte((green*alpha+127)/255);pixel[2]=Rml::byte((blue*alpha+127)/255);pixel[3]=Rml::byte(alpha);
            }
        }
    }
};
class Instancer final:public Rml::FontEffectInstancer {
    Rml::PropertyId top_,bottom_,middle_,middle_at_,bottom_at_;
public:
    Instancer(){
        top_=RegisterProperty("top","#ee4934",true).AddParser("color").GetId();
        bottom_=RegisterProperty("bottom","#650b18",true).AddParser("color").GetId();
        middle_=RegisterProperty("middle","#00000000",true).AddParser("color").GetId();
        middle_at_=RegisterProperty("middle-at","0",true).AddParser("number").GetId();
        bottom_at_=RegisterProperty("bottom-at","1",true).AddParser("number").GetId();
        RegisterShorthand("font-effect","top, bottom, middle, middle-at, bottom-at",Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String&,const Rml::PropertyDictionary& properties)override{
        return MakeVerticalGradientFontEffect(properties.GetProperty(top_)->Get<Rml::Colourb>(),properties.GetProperty(bottom_)->Get<Rml::Colourb>(),
            properties.GetProperty(middle_)->Get<Rml::Colourb>(),properties.GetProperty(middle_at_)->Get<float>(),properties.GetProperty(bottom_at_)->Get<float>());
    }
};
}
Rml::SharedPtr<Rml::FontEffect> MakeVerticalGradientFontEffect(Rml::Colourb top,Rml::Colourb bottom,Rml::Colourb middle,float middle_at,float bottom_at){
    return Rml::MakeShared<VerticalGradient>(top,bottom,middle,middle_at,bottom_at);
}
std::unique_ptr<Rml::FontEffectInstancer> CreateVerticalGradientFontEffectInstancer(){return std::make_unique<Instancer>();}
}
