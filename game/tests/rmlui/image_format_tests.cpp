#include "ui/rmlui/views/control_page_view.h"
#include <RmlUi/Core.h>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
// DOM geometry only. This renderer provides no GPU/pixel-equivalence evidence.
struct Renderer final:Rml::RenderInterface {
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle)override{}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String&)override{size={1,1};return 1;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i)override{return 1;}
    void ReleaseTexture(Rml::TextureHandle)override{}
    void EnableScissorRegion(bool)override{}
    void SetScissorRegion(Rml::Rectanglei)override{}
};
void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    fs::path path;
    Fixture(){path=fs::temp_directory_path()/("pal4-image-format-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Require(fs::create_directory(path),"fresh image format fixture");fs::create_directory(path/"layouts");
        std::ofstream(path/"sprites.txt");std::ofstream(path/"sequences.txt");
        std::ofstream(path/"layouts/format.rml")<<R"(<rml><head><style>body{margin:0dp;} .widget,.sprite{position:absolute;}</style></head><body><div id="canvas" data-name="Root" style="left:0dp;top:0dp;width:800dp;height:600dp;"><div class="widget image" data-name="Image" style="left:10dp;top:20dp;width:200dp;height:100dp;"><img class="sprite normal" /></div></div></body></rml>)";
    }
    ~Fixture(){for(const auto& name:{"layouts/format.rml","sprites.txt","sequences.txt"})fs::remove(path/name);fs::remove(path/"layouts");fs::remove(path);}
};
int main(){Renderer renderer;Rml::SystemInterface system;Fixture fixture;bool initialized=false;
    try{Rml::SetRenderInterface(&renderer);Rml::SetSystemInterface(&system);Require(Rml::Initialise(),"image format RmlUi initialization");initialized=true;
        auto* context=Rml::CreateContext("image-format",{800,600});Require(context,"image format context");
        const std::string xml=R"(<GUILayout><Window Type="DefaultWindow" Name="Root"><Window Type="OiramLook/StaticImage" Name="Image"><Property Name="UnifiedAreaRect" Value="{{0,10},{0,20},{0,210},{0,120}}" /></Window></Window></GUILayout>)";
        {
            auto page=pal4::rmlui::CreateControlPageView(*context,fixture.path.generic_string(),[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(name=="layouts/format.xml")return std::vector<std::uint8_t>(xml.begin(),xml.end());return {};},"format");
            page->SetImage("Image",pal4::portable::UiImage{"fixture.png",0,0,80,30,80,30});page->SetImageFormatting("Image",2,2);page->SetPresented(true);
            const auto check=[&](float x,float y,float w,float h){context->Update();auto* image=context->GetDocument(0)->QuerySelector(".normal");Require(image,"formatted image sprite");const std::array<std::pair<const char*,float>,4> expected{{{"left",x},{"top",y},{"width",w},{"height",h}}};for(const auto& [name,value]:expected){const auto* property=image->GetLocalProperty(name);Require(property,"formatted image local geometry");Require(std::fabs(property->Get<float>()-value)<.01f,"image alignment geometry differs");}};
            check(60,35,80,30);page->SetSize("Image",{300,120});check(110,45,80,30);
            page->SetImageFormatting("Image",0,1);check(0,90,80,30);
            page->SetImageFormatting("Image",3,3);context->Update();auto* image=context->GetDocument(0)->QuerySelector(".normal");Require(image->GetLocalProperty("width")->unit==Rml::Unit::PERCENT,"stretched image must fill control");
            page->SetPresented(false);context->Update();Require(context->GetNumDocuments()==0,"image page close must release document");
            page->SetImageFormatting("Image",2,2);page->SetPresented(true);check(110,45,80,30);
            page->SetImage("Image",pal4::portable::UiImage{"replacement.png",0,0,100,50,100,50});check(100,35,100,50);
            bool rejected=false;try{page->SetImageFormatting("Image",4,0);}catch(const std::invalid_argument&){rejected=true;}Require(rejected,"invalid image alignment accepted");
        }
        context->Update();Require(context->GetNumDocuments()==0,"image owner retirement leaked document");Rml::RemoveContext("image-format");Rml::Shutdown();initialized=false;
        std::cout<<"PASS natural image alignment, resizing, stretch, reopen, replacement and release\n";return 0;
    }catch(const std::exception& error){if(initialized)Rml::Shutdown();std::cerr<<error.what()<<'\n';return 1;}
}
