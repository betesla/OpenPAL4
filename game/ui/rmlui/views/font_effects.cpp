#include "font_effects.h"
#include <RmlUi/Core/ConvolutionFilter.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
namespace pal4::rmlui::detail {
namespace {
// Same circular dilation as RmlUi's outline at integer radii. Round up
// only the atlas padding, retaining fractional coverage at the perimeter.
class PixelOutline final:public Rml::FontEffect {
    int pad_;
    Rml::ConvolutionFilter filter_;
    Rml::Colourb top_,bottom_;
public:
    PixelOutline(float radius,const Rml::FontEffect& source,Rml::Colourb bottom,float scaleX)
        :pad_(int(std::ceil(std::min(32.f,radius/scaleX)))),top_(source.GetColour()),bottom_(bottom){
        SetLayer(Layer::Back);
        // A gradient already contains premultiplied colour in its texture.
        if(!bottom_.alpha)SetColour(top_);
        SetFingerprint(source.GetFingerprint()); // Layer caches belong to a single font size.
        filter_.Initialise(pad_,Rml::FilterOperation::Dilation);
        // Measure stroke distance in display pixels even when a caption is
        // compressed horizontally. The default scale keeps a circular kernel.
        for(int y=-pad_;y<=pad_;++y)for(int x=-pad_;x<=pad_;++x){
            const float dx=x*scaleX;
            filter_[y+pad_][x+pad_]=std::clamp(radius+1.f-std::sqrt(dx*dx+y*y),0.f,1.f);
        }
    }
    bool HasUniqueTexture()const override{return true;}
    bool GetGlyphMetrics(Rml::Vector2i& origin,Rml::Vector2i& size,const Rml::FontGlyph&)const override{
        if(size.x<=0 || size.y<=0)return false;
        origin-=Rml::Vector2i(pad_);
        size+=Rml::Vector2i(2*pad_);
        return true;
    }
    void GenerateGlyphTexture(Rml::byte* destination,Rml::Vector2i size,int stride,const Rml::FontGlyph& glyph)const override{
        if(!glyph.bitmap_data)return;
        filter_.Run(destination,size,stride,Rml::ColorFormat::RGBA8,glyph.bitmap_data,
                    glyph.bitmap_dimensions,Rml::Vector2i(pad_),glyph.color_format);
        if(!bottom_.alpha){
            FillColorValuesFromAlpha(destination,size,stride);
            return;
        }
        // Anchor the ramp to the glyph, so a different outline width does
        // not shift the stops. The base layer still draws the original ink.
        for(int y=0;y<size.y;++y){
            const float t=std::clamp(float(y-pad_)/std::max(1,glyph.bitmap_dimensions.y-1),0.f,1.f);
            const auto mix=[t](int a,int b){return int(std::lround(a+(b-a)*t));};
            const int red=mix(top_.red,bottom_.red),green=mix(top_.green,bottom_.green),
                      blue=mix(top_.blue,bottom_.blue),opacity=mix(top_.alpha,bottom_.alpha);
            for(int x=0;x<size.x;++x){
                auto* pixel=destination+y*stride+4*x;
                const int alpha=(pixel[3]*opacity+127)/255;
                pixel[0]=Rml::byte((red*alpha+127)/255);pixel[1]=Rml::byte((green*alpha+127)/255);
                pixel[2]=Rml::byte((blue*alpha+127)/255);pixel[3]=Rml::byte(alpha);
            }
        }
    }
};
class RelativeOutline final:public Rml::FontEffect {
    float width_,reference_,scaleX_;
    Rml::Colourb bottom_;
    // RmlUi matches layer configurations by effect identity.
    mutable std::unordered_map<int,Rml::SharedPtr<const Rml::FontEffect>> sizes_;
public:
    RelativeOutline(float width,float reference,Rml::Colourb colour,Rml::Colourb bottom,float scaleX)
        :width_(width),reference_(reference),scaleX_(scaleX),bottom_(bottom){
        SetLayer(Layer::Back);
        SetColour(colour);
    }
    Rml::SharedPtr<const Rml::FontEffect> Resolve(int pixels)const{
        auto& effect=sizes_[pixels];
        if(!effect){
            const float radius=std::clamp(width_*pixels/reference_,0.f,32.f);
            effect=Rml::MakeShared<PixelOutline>(radius,*this,bottom_,scaleX_);
        }
        return effect;
    }
};
class RelativeOutlineInstancer final:public Rml::FontEffectInstancer {
    Rml::PropertyId width_,reference_,colour_,bottom_,scaleX_;
public:
    RelativeOutlineInstancer(){
        width_=RegisterProperty("width","1",true).AddParser("number").GetId();
        reference_=RegisterProperty("reference-size","15",true).AddParser("number").GetId();
        colour_=RegisterProperty("color","white",false).AddParser("color").GetId();
        bottom_=RegisterProperty("bottom-color","#00000000",true).AddParser("color").GetId();
        scaleX_=RegisterProperty("scale-x","1",true).AddParser("number").GetId();
        RegisterShorthand("font-effect","width, reference-size, color, bottom-color, scale-x",Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String&,const Rml::PropertyDictionary& properties)override{
        const float width=properties.GetProperty(width_)->Get<float>();
        const float reference=properties.GetProperty(reference_)->Get<float>();
        const float scaleX=properties.GetProperty(scaleX_)->Get<float>();
        if(!(width>0 && width<=reference && std::isfinite(reference) && scaleX>0 && scaleX<=1))return {};
        return Rml::MakeShared<RelativeOutline>(width,reference,properties.GetProperty(colour_)->Get<Rml::Colourb>(),
                                               properties.GetProperty(bottom_)->Get<Rml::Colourb>(),scaleX);
    }
};
// A skin effect through RmlUi's public font API. Glyph shaping, rasterization,
// atlas ownership and outline dilation remain with RmlUi/FreeType.
class VerticalGradient final:public Rml::FontEffect {
    Rml::Colourb top_,bottom_,middle_;
    float middle_at_,bottom_at_,relief_;
public:
    VerticalGradient(Rml::Colourb top,Rml::Colourb bottom,Rml::Colourb middle,float middle_at,float bottom_at,float relief=0)
        :top_(top),bottom_(bottom),middle_(middle),middle_at_(middle_at),bottom_at_(bottom_at),relief_(std::clamp(relief,0.f,1.f)){
        if(!std::isfinite(middle_at)||!std::isfinite(bottom_at)||middle_at<0||bottom_at>1||middle_at>=bottom_at)
            throw std::invalid_argument("font gradient stops must satisfy 0 <= middle < bottom <= 1");
        SetLayer(Layer::Front);
    }
    bool HasUniqueTexture()const override{return true;}
    bool GetGlyphMetrics(Rml::Vector2i&,Rml::Vector2i& size,const Rml::FontGlyph& glyph)const override{
        return glyph.bitmap_data && size.x>0 && size.y>0;
    }
    void GenerateGlyphTexture(Rml::byte* destination,Rml::Vector2i size,int stride,const Rml::FontGlyph& glyph)const override{
        if(!glyph.bitmap_data)return;
        const auto src=glyph.bitmap_dimensions;
        const int width=std::min(size.x,src.x),height=std::min(size.y,src.y);
        const int channels=glyph.color_format==Rml::ColorFormat::RGBA8?4:1;
        const auto mask=[&](int x,int y)->int{
            if(x<0||x>=width||y<0||y>=height)return 0;
            return glyph.bitmap_data[(y*src.x+x)*channels+channels-1];
        };
        const int edge=std::max(1,int(std::lround(height/26.f)));
        for(int y=0;y<height;++y){
            const float position=float(y)/std::max(1,src.y-1);
            const bool first=middle_at_>0&&position<middle_at_;
            const auto& start=first||middle_at_==0?top_:middle_;
            const auto& end=first?middle_:bottom_;
            const float begin=first||middle_at_==0?0:middle_at_,finish=first?middle_at_:bottom_at_;
            const float amount=std::clamp((position-begin)/(finish-begin),0.f,1.f);
            const auto blend=[&](int a,int b){return int(std::lround(a+(b-a)*amount));};
            const int red=blend(start.red,end.red),green=blend(start.green,end.green),blue=blend(start.blue,end.blue),opacity=blend(start.alpha,end.alpha);
            for(int x=0;x<width;++x){
                const int coverage=mask(x,y);
                const int alpha=(coverage*opacity+127)/255;
                auto* pixel=destination+y*stride+x*4;
                // Light the upper-left edge of each stroke inside its original
                // mask. This preserves the counters and the weight of thin glyphs.
                float light=0;
                if(relief_>0 && coverage)
                    light=relief_*(mask(x+edge,y+edge)-mask(x-edge,y-edge))/255.f;
                const auto channel=[&](int base){
                    if(light>0)base+=int(std::lround((255-base)*light));
                    else if(light<0)base+=int(std::lround(base*light*.65f));
                    return Rml::byte((base*alpha+127)/255);
                };
                pixel[0]=channel(red);pixel[1]=channel(green);pixel[2]=channel(blue);pixel[3]=Rml::byte(alpha);
            }
        }
    }
};
class Instancer final:public Rml::FontEffectInstancer {
    Rml::PropertyId top_,bottom_,middle_,middle_at_,bottom_at_,relief_;
public:
    Instancer(){
        top_=RegisterProperty("top","#ee4934",true).AddParser("color").GetId();
        bottom_=RegisterProperty("bottom","#650b18",true).AddParser("color").GetId();
        middle_=RegisterProperty("middle","#00000000",true).AddParser("color").GetId();
        middle_at_=RegisterProperty("middle-at","0",true).AddParser("number").GetId();
        bottom_at_=RegisterProperty("bottom-at","1",true).AddParser("number").GetId();
        relief_=RegisterProperty("relief","0",true).AddParser("number").GetId();
        RegisterShorthand("font-effect","top, bottom, middle, middle-at, bottom-at, relief",Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String&,const Rml::PropertyDictionary& properties)override{
        return Rml::MakeShared<VerticalGradient>(properties.GetProperty(top_)->Get<Rml::Colourb>(),properties.GetProperty(bottom_)->Get<Rml::Colourb>(),
            properties.GetProperty(middle_)->Get<Rml::Colourb>(),properties.GetProperty(middle_at_)->Get<float>(),
            properties.GetProperty(bottom_at_)->Get<float>(),properties.GetProperty(relief_)->Get<float>());
    }
};
}
bool ReplacesGlyphFill(const Rml::FontEffect& effect){
    return dynamic_cast<const VerticalGradient*>(&effect)!=nullptr;
}
Rml::SharedPtr<Rml::FontEffect> MakeVerticalGradientFontEffect(Rml::Colourb top,Rml::Colourb bottom,Rml::Colourb middle,float middle_at,float bottom_at){
    return Rml::MakeShared<VerticalGradient>(top,bottom,middle,middle_at,bottom_at);
}
std::unique_ptr<Rml::FontEffectInstancer> CreateVerticalGradientFontEffectInstancer(){return std::make_unique<Instancer>();}
std::unique_ptr<Rml::FontEffectInstancer> CreateRelativeOutlineInstancer(){return std::make_unique<RelativeOutlineInstancer>();}
Rml::SharedPtr<const Rml::FontEffect> ResolveRelativeOutline(const Rml::FontEffect& effect,int font_pixels){
    const auto* outline=dynamic_cast<const RelativeOutline*>(&effect);
    return outline && font_pixels>0?outline->Resolve(font_pixels):nullptr;
}
}
