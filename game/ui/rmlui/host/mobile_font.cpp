#include "mobile_font.h"
#include "../mobile_ui.h"
#include "core/session/text_sampling.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <RmlUi/Core.h>
#include "FontEngineInterfaceDefault.h"
#include "FontFaceHandleDefault.h"
#include "FontProvider.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace pal4::rmlui::detail {

void StrengthenGlyph(const Rml::FontGlyph& glyph, int pixel_size) {
    auto* mask = glyph.bitmap_owned_data.get();
    if (!mask || glyph.color_format != Rml::ColorFormat::A8)
        return;
    const auto [width, height] = glyph.bitmap_dimensions;
    // Increase mid-tone coverage, not the footprint. Copying ink from adjacent
    // pixels closes one-pixel gaps in small CJK glyphs and casts a grey fringe
    // to the right/bottom. For normalized alpha a, a + k*a²*(1-a) is monotone
    // for 0 <= k <= 1 and keeps both transparent and solid pixels unchanged.
    const int weight = std::clamp(pixel_size * 4, 92, 112);
    constexpr int divisor = 255 * 255 * 128;
    for (int i = 0; i < width * height; ++i) {
        const int alpha = mask[i];
        const int extra = (255 - alpha) * alpha * alpha * weight;
        mask[i] = static_cast<Rml::byte>(alpha + (extra + divisor / 2) / divisor);
    }
}

namespace {
// The default engine owns the glyphs until ReleaseFontResources. Adjust coverage
// before it builds the atlas; shaping, advances, kerning and draw calls are unchanged.
class MobileFontEngine final : public Rml::FontEngineInterfaceDefault {
    using Base=Rml::FontEngineInterfaceDefault;
    using Handle=Rml::FontFaceHandle;
    using Effects=Rml::FontEffectsHandle;
    struct Sampling {
        Handle face{};
        float ratio{};
        std::unordered_map<Effects,Effects> effects;
        bool disabled{};
    };
    std::unordered_map<Handle,Sampling> samples_;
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
    std::unordered_map<Rml::FontFaceHandle, std::size_t> counts_;
    std::unordered_set<const Rml::byte*> processed_;

    void Prepare(Rml::FontFaceHandle handle) {
        if(!MobileUiEnabled())return;
        // This is the same type returned by FontEngineInterfaceDefault::GetFontFaceHandle.
        const auto& face = *reinterpret_cast<const Rml::FontFaceHandleDefault*>(handle);
        const auto& glyphs = face.GetGlyphs();
        auto& count = counts_[handle];
        if (count == glyphs.size())
            return;
        const int size = face.GetFontMetrics().size;
        for (const auto& [ch, glyph] : glyphs) {
            if (!glyph.bitmap_data || glyph.color_format != Rml::ColorFormat::A8 ||
                !processed_.insert(glyph.bitmap_data).second)
                continue;
            if (glyph.bitmap_owned_data) {
                StrengthenGlyph(glyph, size);
                continue;
            }
            // Fallback faces lend their mask through WeakCopy. Only write via
            // its owner and never strengthen a shared bitmap twice.
            for (int i = 0; i < Rml::FontProvider::CountFallbackFontFaces(); ++i) {
                const auto* fallback = Rml::FontProvider::GetFallbackFontFace(i, size);
                if (!fallback || fallback == &face)
                    continue;
                const auto& candidates = fallback->GetGlyphs();
                const auto it = candidates.find(ch);
                if (it != candidates.end() && it->second.bitmap_owned_data.get() == glyph.bitmap_data) {
                    StrengthenGlyph(it->second, size);
                    break;
                }
            }
        }
        count = glyphs.size();
    }

public:
    Handle GetFontFaceHandle(const Rml::String& family,Rml::Style::FontStyle style,Rml::Style::FontWeight weight,int size) override{
        const auto* choice=portable::text::Lookup(family);
        if(!choice)return Base::GetFontFaceHandle(family,style,weight,size);
        auto actual=family;
        Handle face{};
        if(!choice->file.empty()){
            actual="vk-user-"+family;
            face=Base::GetFontFaceHandle(actual,style,weight,size);
        }
        if(!face){actual=family;face=Base::GetFontFaceHandle(actual,style,weight,size);}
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
        const auto result=Base::PrepareFontEffects(face,list);
        if(auto i=samples_.find(face);i!=samples_.end()&&!i->second.disabled){
            auto& sample=i->second;
            try{sample.effects[result]=Base::PrepareFontEffects(sample.face,list);}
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
        if(auto i=samples_.find(handle);i!=samples_.end()&&!i->second.disabled){
            auto& target=i->second;
            try{
                auto large=shaping;
                large.letter_spacing*=target.ratio;
                // Metrics, line breaking, caret and dialogue progression stay
                // in the requested logical size. Rasterise only the ink at HD.
                const auto width=Base::GetStringWidth(handle,text,shaping,Rml::Character::Null);
                Base::GetStringWidth(target.face,text,large,Rml::Character::Null);
                Prepare(target.face);
                Rml::TexturedMeshList rendered;
                const auto pixels=Base::GenerateString(renderer,target.face,target.effects.at(effects),
                    text,{0,0},colour,opacity,large,rendered);
                const float sx=pixels&&width?float(width)/float(pixels):1.f/target.ratio;
                for(auto& part:rendered)if(!part.mesh.vertices.empty()){
                    // Force lazy atlas upload before replacing the caller's
                    // geometry. On rejection draw the original-size face.
                    if(!part.texture||part.texture.GetDimensions().x<=0)throw std::runtime_error("HD glyph texture unavailable");
                    for(auto& v:part.mesh.vertices){
                        v.position.x=position.x+v.position.x*sx;
                        v.position.y=position.y+v.position.y/target.ratio;
                    }
                }
                Append(meshes,std::move(rendered));
                return width;
            }catch(const std::exception& e){
                target.disabled=true;
                std::clog<<"UI raster fallback reason="<<e.what()<<'\n';
            }
        }
        Prepare(handle);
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
        counts_.clear();
        processed_.clear();
        FontEngineInterfaceDefault::ReleaseFontResources();
    }
};
}

std::unique_ptr<Rml::FontEngineInterface> CreateMobileFontEngine() {
    return std::make_unique<MobileFontEngine>();
}
}
