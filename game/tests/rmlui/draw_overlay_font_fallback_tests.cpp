#include "ui/rmlui/views/draw_overlay_view.h"
#include <RmlUi/Core.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Render final:Rml::RenderInterface {
    unsigned submissions{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle)override{++submissions;}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&,const Rml::String&)override{return 0;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i)override{return 1;}
    void ReleaseTexture(Rml::TextureHandle)override{}
    void EnableScissorRegion(bool)override{}
    void SetScissorRegion(Rml::Rectanglei)override{}
};
struct Assets final:Rml::FileInterface {
    std::string catalog,xml;
    bool LoadFile(const Rml::String& path,Rml::String& data)override{
        if(path.ends_with("/sprites.txt") || path.ends_with("/sequences.txt"))data.clear();
        else if(path.ends_with("/font-metrics.txt"))data=catalog;
        else if(path.ends_with("/fonts/system.xml"))data=xml;
        else return false;
        return true;
    }
    Rml::FileHandle Open(const Rml::String&)override{return 0;}
    void Close(Rml::FileHandle)override{}
    std::size_t Read(void*,std::size_t,Rml::FileHandle)override{return 0;}
    bool Seek(Rml::FileHandle,long,int)override{return false;}
    std::size_t Tell(Rml::FileHandle)override{return 0;}
};
}
int main(int argc,char** argv)try{
    Check(argc==2,"pass a TrueType font with Latin glyph coverage");
    std::ifstream stream(std::filesystem::u8path(argv[1]),std::ios::binary);
    const std::vector<std::uint8_t> font(std::istreambuf_iterator<char>(stream),{});
    Check(!font.empty(),"missing font fixture");
    Assets assets;Render renderer;Rml::SetFileInterface(&assets);Rml::SetRenderInterface(&renderer);
    Check(Rml::Initialise(),"RmlUi initialization failed");
    struct Cleanup{~Cleanup(){Rml::Shutdown();Rml::SetFileInterface(nullptr);Rml::SetRenderInterface(nullptr);}} cleanup;
    Check(Rml::LoadFontFace(Rml::Span<const Rml::byte>(font.data(),font.size()),"pal4-system",
                            Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal),"could not load test font");
    auto* context=Rml::CreateContext("overlay-font-test",{800,600});
    Check(context,"test context unavailable");
    const pal4::portable::UiReader reader=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
        if(name=="fonts/system.font"){
            const std::string text=R"(<Font Type="Dynamic" Filename="gamedata/ui/fonts/system.ttf" Size="13"/>)";
            return std::vector<std::uint8_t>(text.begin(),text.end());
        }
        if(name=="fonts/system.ttf")return font;
        return {};
    };
    const auto view=[&]{return pal4::rmlui::CreateDrawOverlayView(*context,"fixture",reader,[](const auto& draw){draw();});};
    {
        auto stock=view(); // Existing stock packages have a present, zero-byte catalog.
        const auto width=stock->MeasureText("system","Testing",1);
        Check(width>0 && stock->FontLineSpacing("system")>0,"stock fallback metrics unavailable");
        Check(std::abs(stock->MeasureText("system","Testing\nA",2)-2*width)<.01f,"stock multiline width");
        stock->Text("system","Testing\nA",{20,20,400,120},{0,0,800,600},1,1);
        stock->Render();
        Check(renderer.submissions>=2 && stock->Snapshot().rendered_fonts.at("system")==1,"stock text did not render both lines");
    }
    assets.catalog="system:13\tfonts/system.xml\n";
    assets.xml=R"(<SourceFontMetrics Version="1" Size="13" LineSpacing="42" Baseline="10"><Glyph Codepoint="65" Advance="17" Right="21"/></SourceFontMetrics>)";
    {
        auto exact=view();
        Check(exact->MeasureText("system","A",1)==21 && exact->FontLineSpacing("system")==42,"exact converted metrics lost precedence");
    }
    assets.xml="<invalid/>";
    {
        auto malformed=view();bool rejected{};
        try{(void)malformed->MeasureText("system","A",1);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected,"invalid supplied metrics incorrectly fell back");
    }
    std::cout<<"draw overlay stock fallback, exact precedence, and malformed catalog rejection passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}