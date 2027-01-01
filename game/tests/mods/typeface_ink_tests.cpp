// Standalone headless Rml + FreeType contract. Link pal4_rmlui_host.
// Pass two real CJK faces (for example the private original kai.ttf and simsun.ttc).
#include "ui/rmlui/host/mobile_font.h"
#include "core/session/text_sampling.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/RenderManager.h>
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
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle)override{}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&,const Rml::String&)override{return 0;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> data,Rml::Vector2i)override{
        for(std::size_t i=3;i<data.size();i+=4)ink+=unsigned(data[i]!=0);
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
    auto engine=pal4::rmlui::detail::CreateMobileFontEngine();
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
        Rml::RemoveContext("ink");
    }catch(...){Rml::Shutdown();throw;}
    Rml::Shutdown();
    check(gpu.textures&&gpu.textures==gpu.released,"font atlas leak");
    std::cout<<"PASS user fallback, ink, metrics, multiple lines and "<<gpu.released<<" atlas releases\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
