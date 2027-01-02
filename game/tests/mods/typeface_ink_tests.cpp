// Standalone headless Rml + FreeType contract. Link pal4_rmlui_host.
// Pass two real CJK faces (for example the private original kai.ttf and simsun.ttc).
#include "ui/rmlui/host/mobile_font.h"
#include "ui/rmlui/views/font_effects.h"
#include "core/session/text_sampling.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/RenderManager.h>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>
namespace {
void check(bool good,const char* reason){if(!good)throw std::runtime_error(reason);}
struct Clock final:Rml::SystemInterface{double GetElapsedTime()override{return 0;}};
struct Recorder final:Rml::RenderInterface{
    unsigned textures{},released{},ink{};
    std::uint64_t coverage{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle)override{}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&,const Rml::String&)override{return 0;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> data,Rml::Vector2i)override{
        for(std::size_t i=3;i<data.size();i+=4){ink+=unsigned(data[i]!=0);coverage+=data[i];}
        return ++textures;
    }
    void ReleaseTexture(Rml::TextureHandle)override{++released;}
    void EnableScissorRegion(bool)override{}
    void SetScissorRegion(Rml::Rectanglei)override{}
};
std::vector<Rml::byte> load(const char* path){
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>{}};
}
}
int main(int argc,char** argv)try{
    check(argc==3,"expected two original CJK faces");
    auto normal=load(argv[1]),alternative=load(argv[2]);
    Clock clock;Recorder gpu;
    pal4::portable::text::Faces faces{{"dialogue",{"ui-fonts/test.ttc",2.f}},{"stock",{"ui-fonts/missing.ttf",1.f}}};
    pal4::portable::text::Binding bind(faces);
    auto engine=pal4::rmlui::detail::CreateUiFontEngine();
    Rml::SetRenderInterface(&gpu);Rml::SetSystemInterface(&clock);Rml::SetFontEngineInterface(engine.get());
    check(Rml::Initialise(),"Rml initialize");
    try{
        const auto style=Rml::Style::FontStyle::Normal;
        const auto weight=Rml::Style::FontWeight::Normal;
        auto loadFace=[&](auto& bytes,const char* name){
            check(Rml::LoadFontFace(Rml::Span<const Rml::byte>(bytes.data(),bytes.size()),name,style,weight,true),"register CJK face");
        };
        loadFace(normal,"stock");loadFace(normal,"dialogue");loadFace(alternative,"vk-user-dialogue");
        auto* context=Rml::CreateContext("ink",{800,600});check(context!=nullptr,"create context");
        auto handle=engine->GetFontFaceHandle("dialogue",style,weight,20);
        check(handle&&handle==engine->GetFontFaceHandle("vk-user-dialogue",style,weight,20),"override ignored");
        check(engine->GetFontFaceHandle("stock",style,weight,20)!=0,"missing alias failed to fall back");
        check(engine->GetFontMetrics(handle).size==20,"HD multiplier changed size");
        const Rml::String zh="zh";const Rml::TextShapingContext shaping{zh};
        // Exercise the in-memory UI registration, including glyphs added
        // after startup. A bold heading must not alter ordinary text.
        loadFace(normal,"pal4-libian");
        const auto bold=Rml::Style::FontWeight::Bold;
        check(engine->GetFontFaceHandle("stock",style,bold,25)==engine->GetFontFaceHandle("stock",style,weight,25),
              "unexpected synthetic weight on a stock font");
        for(int size:{14,17,20,25,30,60}){
            const auto regular=engine->GetFontFaceHandle("pal4-libian",style,weight,size);
            const auto role=engine->GetFontFaceHandle("pal4-libian",style,Rml::Style::FontWeight(500),size);
            const auto column=engine->GetFontFaceHandle("pal4-libian",style,Rml::Style::FontWeight(600),size);
            const auto heading=engine->GetFontFaceHandle("pal4-libian",style,bold,size);
            check(regular&&role&&column&&heading&&regular!=role&&role!=column&&column!=heading,"missing separate heading faces");
            const Rml::String title="名称数量云天河韩菱纱柳梦璃慕容紫英";
            const int advance=engine->GetStringWidth(regular,title,shaping);
            check(advance>0&&advance==engine->GetStringWidth(role,title,shaping)&&advance==engine->GetStringWidth(column,title,shaping)&&
                  advance==engine->GetStringWidth(heading,title,shaping),"bold changed text layout");
            auto coverage=[&](Rml::FontFaceHandle face){
                const auto before=gpu.coverage;
                Rml::TexturedMeshList parts;
                engine->GenerateString(context->GetRenderManager(),face,0,title,{0,0},
                    Rml::ColourbPremultiplied(255,255,255,255),1.f,shaping,parts);
                for(auto& part:parts)if(!part.mesh.vertices.empty())
                    check(part.texture.GetDimensions().x>0,"heading atlas missing");
                return gpu.coverage-before;
            };
            const auto plain=coverage(regular);
            const auto name=coverage(role);
            const auto medium=coverage(column);
            check(plain>0&&name>plain&&medium>name&&coverage(heading)>medium,"unexpected heading weight order");
            check(coverage(regular)==0&&coverage(role)==0&&coverage(column)==0&&coverage(heading)==0,"heading atlas was not reused");
        }
        const Rml::String paragraph="云天河，韩菱纱。";
        const int width=engine->GetStringWidth(handle,paragraph,shaping);
        Rml::TexturedMeshList lines;
        auto vertices=[&]{std::size_t n=0;for(const auto& m:lines)n+=m.mesh.vertices.size();return n;};
        auto draw=[&](float baseline){
            int measured=engine->GenerateString(context->GetRenderManager(),handle,0,paragraph,{1,baseline},
                Rml::ColourbPremultiplied(255,255,255,255),1.f,shaping,lines);
            check(measured==width&&width>0,"logical line width changed");
        };
        draw(25);const auto count=vertices();draw(50);
        check(count>0&&vertices()==2*count&&gpu.ink>0,"missing HD atlas or dropped first line");
        // Compare a supersampled glyph with the same face rasterized directly.
        // Using separate X and Y correction factors would change its shape.
        const auto full=engine->GetFontFaceHandle("vk-user-dialogue",style,weight,40);
        auto render=[&](Rml::FontFaceHandle face,Rml::FontEffectsHandle effects){
            Rml::TexturedMeshList result;
            engine->GenerateString(context->GetRenderManager(),face,effects,"云iM",{0,0},
                Rml::ColourbPremultiplied(255,255,255,255),1.f,shaping,result);
            return result;
        };
        const auto direct=render(full,0),sample=render(handle,0);
        check(!sample.empty() && sample.size()==direct.size(),"font sampling layers differ");
        for(std::size_t i=0;i<direct.size();++i){
            const auto& a=direct[i].mesh.vertices;
            const auto& b=sample[i].mesh.vertices;
            check(a.size()==b.size(),"font sampling geometry differs");
            for(std::size_t j=0;j<a.size();++j)
                check(a[j].position==b[j].position*2.f,"glyph was stretched during sampling");
        }
        const auto gradient=pal4::rmlui::detail::MakeVerticalGradientFontEffect({80,60,30,255},{0,5,15,255});
        for(const auto face:{handle,full}){
            const auto effects=engine->PrepareFontEffects(face,{gradient});
            const auto shaded=render(face,effects);
            check(shaded.size()==2 && !shaded[0].mesh.vertices.empty() && !shaded[1].mesh.vertices.empty(),
                  "missing gradient geometry");
            for(const auto& v:shaded[0].mesh.vertices)check(v.colour.alpha==0,"gradient doubled glyph coverage");
            for(const auto& v:shaded[1].mesh.vertices)check(v.colour.alpha==255,"gradient opacity lost");
            const auto plain=render(face,0);
            check(plain.front().mesh.vertices.front().colour.alpha==255,"ordinary text disappeared after gradient");
        }
        Rml::RemoveContext("ink");
    }catch(...){Rml::Shutdown();throw;}
    Rml::Shutdown();
    check(gpu.textures&&gpu.textures==gpu.released,"font atlas leak");
    std::cout<<"PASS user fallback, ink, metrics, multiple lines and "<<gpu.released<<" atlas releases\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
