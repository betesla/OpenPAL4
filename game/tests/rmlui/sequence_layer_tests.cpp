#include "ui/rmlui/views/session.h"
#include "ui/game/ui_sequence.h"
#include <RmlUi/Core.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Renderer final:Rml::RenderInterface{
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle)override{}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String&)override{size={1,1};return 1;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i)override{return 1;}
    void ReleaseTexture(Rml::TextureHandle)override{}
    void EnableScissorRegion(bool)override{}
    void SetScissorRegion(Rml::Rectanglei)override{}
};
struct Fixture{
    std::filesystem::path root=std::filesystem::temp_directory_path()/("pal4-sequence-layers-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture(){
        std::filesystem::create_directories(root/"layouts");std::filesystem::create_directories(root/"sequences");
        std::ofstream(root/"sprites.txt")<<"set:probe image:a\tsprites/a.tga\nset:probe image:b\tsprites/b.tga\n";
        std::ofstream catalog(root/"sequences.txt");
        for(const auto* name:{"shared","raw","static"}){
            catalog<<name<<"\tsequences/"<<name<<".seqimage\n";
            std::ofstream(root/"sequences"/(std::string(name)+".seqimage"))<<"<SequenceImage Name='"<<name<<"' LoopCount='0' FrameCount='2'><ImageFrame Index='0' Duration='0.3' Imageset='probe' Image='a'/><ImageFrame Index='1' Duration='0.3' Imageset='probe' Image='b'/></SequenceImage>";
        }
        std::ofstream f(root/"layouts/Probe.rml");
        f<<"<rml><head><style>#canvas{width:800dp;height:600dp;} [data-sequence-frame]{display:none;} .sequence-frame-active[data-sequence-frame]{display:block;}</style></head><body><div id='canvas'>";
        for(const auto* name:{"A","B"})f<<"<div data-name='"<<name<<"' data-hover-sequence='shared' data-layout-owned='image'><img class='normal' src='blank.tga'/><div class='hover'><img data-sequence-frame='0' class='sequence-frame-active' src='clean-a.tga'/><img data-sequence-frame='1' src='clean-b.tga'/></div></div>";
        f<<"<div data-name='C' data-hover-sequence='raw'><img class='normal' src='initial.tga'/></div><div data-name='S' data-sequence='static'><img class='normal' src='initial.tga'/></div></div></body></rml>";
    }
    ~Fixture(){std::error_code ec;std::filesystem::remove_all(root,ec);}
};
void Run(Rml::Context& context,const Fixture& f){
    pal4::rmlui::Session session(context,f.root.generic_string());
    auto open=[&]{session.Open("p",(f.root/"layouts/Probe.rml").generic_string());};open();
    auto frame=[&](const char* name,const char* expected){Rml::ElementList images;session.Element("p",name).QuerySelectorAll(images,"[data-sequence-frame]");unsigned count{};
        for(auto* image:images)if(image->IsVisible()){++count;Check(image->GetAttribute<Rml::String>("data-sequence-frame","")==expected,"shared hover frame differs between consumers");Check(image->GetAttribute<Rml::String>("src","").starts_with("clean-"),"authored frame replaced by source URI");}Check(count==1,"authored sequence paints multiple/no frames");};
    session.AdvanceTime(.16f);context.Update();
    // Each binding advances the shared resource, then all drawHover consumers
    // read its final state: two updates reach .32, not .16.
    frame("A","1");frame("B","1");
    Check(session.HoverSequenceFrame("p","A")->image=="b","alpha metadata differs from rendered shared frame");
    Check(session.Element("p","C").QuerySelector(".hover")->GetAttribute<Rml::String>("src","").ends_with("sprites/a.tga"),"source hover layer fallback");
    Check(session.Element("p","S").QuerySelector(".normal")->GetAttribute<Rml::String>("src","").ends_with("sprites/a.tga"),"normal sequence regression");
    session.SetImage("p","A","original-word.tga");session.AdvanceTime(.16f);context.Update();frame("A","0");frame("B","0");
    Check(session.Element("p","A").QuerySelector(".normal")->GetAttribute<Rml::String>("src","")=="blank.tga","image ownership lost");
    Check(session.Element("p","C").QuerySelector(".hover")->GetAttribute<Rml::String>("src","").ends_with("sprites/b.tga"),"unhovered clock did not advance");
    session.Close("p");context.Update();session.AdvanceTime(1.f);open();session.AdvanceTime(0);context.Update();frame("A","0");
    auto* missing=session.Element("p","A").QuerySelector("[data-sequence-frame='1']");missing->SetAttribute("data-sequence-frame","0");
    bool rejected{};try{session.AdvanceTime(.16f);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected,"missing/duplicate authored frame silently accepted");session.CloseAll();context.Update();Check(context.GetNumDocuments()==0,"sequence documents leaked");
}
}
int main(){Renderer renderer;Rml::SystemInterface system;bool initialized{};
    try{Fixture fixture;Rml::SetRenderInterface(&renderer);Rml::SetSystemInterface(&system);Check(Rml::Initialise(),"RmlUi startup");initialized=true;
        auto* context=Rml::CreateContext("sequence-layer-contract",{800,600});Check(context!=nullptr,"sequence context");Run(*context,fixture);
        Rml::RemoveContext("sequence-layer-contract");Rml::Shutdown();initialized=false;
        std::cout<<"PASS declared sequence frames, shared hover clocks, original frame metadata, image ownership and normal fallback\n";return 0;
    }catch(const std::exception& e){if(initialized)Rml::Shutdown();std::cerr<<e.what()<<'\n';return 1;}
}
