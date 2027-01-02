#include "mobile_font.h"
#include "../views/font_effects.h"
#include "core/session/text_sampling.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <RmlUi/Core.h>
#include "FontEngineInterfaceDefault.h"
#include "FontProvider.h"
#include <algorithm>
#include <set>
#include <unordered_map>

namespace pal4::rmlui::detail {

namespace {
class UiFontEngine final : public Rml::FontEngineInterfaceDefault {
    using Base=Rml::FontEngineInterfaceDefault;
    using Handle=Rml::FontFaceHandle;
    using Effects=Rml::FontEffectsHandle;
    struct Sampling {
        Handle face{};
        float ratio{};
        std::unordered_map<Effects,Effects> effects;
        bool disabled{};
    };
    bool has_simhei_{};
    std::unordered_map<Handle,Sampling> samples_;
    std::set<std::pair<Handle,Effects>> custom_fills_;
    Effects PrepareAtSize(Handle face,const Rml::FontEffectList& list){
        if(list.empty())return Base::PrepareFontEffects(face,list);
        const int pixels=Base::GetFontMetrics(face).size;
        Rml::FontEffectList resolved;
        for(std::size_t i=0;i<list.size();++i){
            if(auto outline=ResolveRelativeOutline(*list[i],pixels)){
                if(resolved.empty())resolved=list;
                resolved[i]=std::move(outline);
            }
        }
        return Base::PrepareFontEffects(face,resolved.empty()?list:resolved);
    }
    // Rml sends all lines of a paragraph into the same list. Merge by
    // layer/texture, and never replace previous lines during an HD fallback.
    static void Append(Rml::TexturedMeshList& dest,Rml::TexturedMeshList&& src){
        if(dest.empty()){dest=std::move(src);return;}
        for(std::size_t i=0;i<src.size();++i){
            auto& incoming=src[i];
            if(i>=dest.size()||!(dest[i].texture==incoming.texture)){
                dest.push_back(std::move(incoming));continue;
            }
            auto& drawing=dest[i].mesh;
            const auto offset=int(drawing.vertices.size());
            drawing.vertices.insert(drawing.vertices.end(),incoming.mesh.vertices.begin(),incoming.mesh.vertices.end());
            for(int index:incoming.mesh.indices)drawing.indices.push_back(offset+index);
        }
    }
public:
    using Base::LoadFontFace;
    bool LoadFontFace(Rml::Span<const Rml::byte> bytes,int index,const Rml::String& family,
                      Rml::Style::FontStyle style,Rml::Style::FontWeight weight,bool fallback) override{
        if(!Base::LoadFontFace(bytes,index,family,style,weight,fallback))return false;
        if(family=="pal4-simhei")has_simhei_=true;
        // Derive each weight directly from the original face. Names (500)
        // use half the bold expansion. Column headings keep their own weight.
        if(family=="pal4-libian" && weight==Rml::Style::FontWeight::Normal)
            return Rml::FontProvider::LoadSyntheticBoldFace(bytes,index,family,style,Rml::Style::FontWeight(500),.01f)
                && Rml::FontProvider::LoadSyntheticBoldFace(bytes,index,family,style,Rml::Style::FontWeight(600),.015f)
                && Rml::FontProvider::LoadSyntheticBoldFace(bytes,index,family,style,Rml::Style::FontWeight::Bold,.02f);
        return true;
    }
    Handle GetFontFaceHandle(const Rml::String& family,Rml::Style::FontStyle style,Rml::Style::FontWeight weight,int size) override{
        const auto* choice=portable::text::Lookup(family);
        // Use the installed HD face for System only. Original fonts stay in
        // the glyph fallback chain and explicit user overrides take priority.
        static const Rml::String simhei="pal4-simhei";
        const Rml::String& preferred=has_simhei_ && family=="pal4-system"?simhei:family;
        if(!choice)return Base::GetFontFaceHandle(preferred,style,weight,size);
        auto actual=preferred;
        Handle face{};
        if(!choice->file.empty()){
            actual="vk-user-"+family;
            face=Base::GetFontFaceHandle(actual,style,weight,size);
        }
        if(!face){actual=preferred;face=Base::GetFontFaceHandle(actual,style,weight,size);}
        if(!face||size<1||size>256||choice->scale<=1||samples_.count(face))return face;
        const int pixels=std::min(256,int(std::lround(float(size)*choice->scale)));
        if(pixels<=size)return face;
        auto& sample=samples_[face];
        try{
            sample.face=Base::GetFontFaceHandle(actual,style,weight,pixels);
            sample.ratio=float(pixels)/float(size);
            sample.disabled=!sample.face||sample.face==face;
            sample.effects.emplace(Effects{},Effects{});
            std::clog<<"UI raster family="<<family<<" layout="<<size<<" pixels="<<pixels<<" fallback="<<sample.disabled<<'\n';
        }catch(const std::exception&){sample.disabled=true;}
        return face;
    }
    Effects PrepareFontEffects(Handle face,const Rml::FontEffectList& list) override{
        const auto result=PrepareAtSize(face,list);
        if(std::any_of(list.begin(),list.end(),[](const auto& effect){return ReplacesGlyphFill(*effect);}))
            custom_fills_.emplace(face,result);
        if(auto i=samples_.find(face);i!=samples_.end()&&!i->second.disabled){
            auto& sample=i->second;
            try{sample.effects[result]=PrepareAtSize(sample.face,list);}
            catch(const std::exception&){sample.disabled=true;}
        }
        return result;
    }
    int GetVersion(Handle face) override{
        const int normal=Base::GetVersion(face);
        const auto i=samples_.find(face);
        if(i==samples_.end())return normal;
        // Invalidate cached geometry when either glyph atlas is rebuilt.
        const auto scaled=i->second.disabled ? 0u : static_cast<unsigned>(Base::GetVersion(i->second.face));
        return static_cast<int>((static_cast<unsigned>(normal)*65537u+scaled+1u)&0x7fffffffu);
    }
    int GenerateString(Rml::RenderManager& renderer, Rml::FontFaceHandle handle, Rml::FontEffectsHandle effects,
                       Rml::StringView text, Rml::Vector2f position, Rml::ColourbPremultiplied colour,
                       float opacity, const Rml::TextShapingContext& shaping, Rml::TexturedMeshList& meshes) override {
        // RmlUi always inserts a solid base layer. The gradient supplies its
        // own glyph coverage, so drawing both would darken antialiased edges.
        if(effects && custom_fills_.contains({handle,effects}))
            colour=Rml::ColourbPremultiplied(0,0,0,0);
        if(auto i=samples_.find(handle);i!=samples_.end()&&!i->second.disabled){
            auto& target=i->second;
            try{
                auto large=shaping;
                large.letter_spacing*=target.ratio;
                // Metrics, line breaking, caret and dialogue progression stay
                // in the requested logical size. Rasterise only the ink at HD.
                const auto width=Base::GetStringWidth(handle,text,shaping,Rml::Character::Null);
                Base::GetStringWidth(target.face,text,large,Rml::Character::Null);
                Rml::TexturedMeshList rendered;
                Base::GenerateString(renderer,target.face,target.effects.at(effects),
                    text,{0,0},colour,opacity,large,rendered);
                // Hinting can round the two advances differently. Use the
                // same sampling ratio on both axes and keep the layout advance.
                for(auto& part:rendered)if(!part.mesh.vertices.empty()){
                    // Force lazy atlas upload before replacing the caller's
                    // geometry. On rejection draw the original-size face.
                    if(!part.texture||part.texture.GetDimensions().x<=0)throw std::runtime_error("HD glyph texture unavailable");
                    for(auto& v:part.mesh.vertices){
                        v.position=position+v.position/target.ratio;
                    }
                }
                Append(meshes,std::move(rendered));
                return width;
            }catch(const std::exception& e){
                target.disabled=true;
                std::clog<<"UI raster fallback reason="<<e.what()<<'\n';
            }
        }
        if(samples_.count(handle)){
            Rml::TexturedMeshList native;
            const auto width=Base::GenerateString(renderer,handle,effects,text,position,colour,opacity,shaping,native);
            Append(meshes,std::move(native));
            return width;
        }
        return FontEngineInterfaceDefault::GenerateString(renderer, handle, effects, text, position,
                                                          colour, opacity, shaping, meshes);
    }

    void ReleaseFontResources() override {
        samples_.clear();
        custom_fills_.clear();
        FontEngineInterfaceDefault::ReleaseFontResources();
    }
};
}

std::unique_ptr<Rml::FontEngineInterface> CreateUiFontEngine() {
    return std::make_unique<UiFontEngine>();
}
}
