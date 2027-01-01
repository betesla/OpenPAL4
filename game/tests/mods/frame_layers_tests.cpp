// Real Rml context with in-memory documents and a recording renderer. No game
// files or device needed; verifies both submitted *colours* and restoration.
#include "ui/rmlui/views/frame_layers.h"
#include <iostream>
#include <map>

namespace {
struct Recorder final:Rml::RenderInterface {
    std::map<Rml::CompiledGeometryHandle,unsigned> colors;
    unsigned serial{},drawn{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,Rml::Span<const int>) override {
        unsigned channels{};
        for(const auto& v:vertices)if(v.colour.alpha){
            if(v.colour.red)channels|=1;
            if(v.colour.green)channels|=2;
            if(v.colour.blue)channels|=4;
        }
        const auto id=Rml::CompiledGeometryHandle(++serial);
        colors.emplace(id,channels);
        return id;
    }
    void RenderGeometry(Rml::CompiledGeometryHandle id,Rml::Vector2f,Rml::TextureHandle)override{
        drawn|=colors.at(id);
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle id)override{colors.erase(id);}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&,const Rml::String&)override{return 0;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i)override{return 0;}
    void ReleaseTexture(Rml::TextureHandle)override{}
    void EnableScissorRegion(bool)override{}
    void SetScissorRegion(Rml::Rectanglei)override{}
};
void check(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
}

int main()try{
    namespace layer=pal4::rmlui::layers;
    namespace ctl=pal4::mods::controls;
    using ctl::Layer;
    Rml::SystemInterface clock;Recorder renderer;
    Rml::SetSystemInterface(&clock);Rml::SetRenderInterface(&renderer);
    check(Rml::Initialise(),"Rml init");
    auto* context=Rml::CreateContext("frame-layers",{800,600});
    check(context!=nullptr,"test context");
    auto page=[&](const std::string& file,const std::string& color,int x){
        auto* d=context->LoadDocumentFromMemory(
            "<rml><head><style>body{margin:0;} #target{position:absolute;left:"+std::to_string(x)+
            "px;top:10px;width:36px;height:36px;background-color:"+color+
            ";}</style></head><body><div id='target'/></body></rml>","layouts/"+file+".rml");
        check(d!=nullptr,"test document");
        d->Show(Rml::ModalFlag::None,Rml::FocusFlag::None);return d;
    };
    auto* hud=page("CombatRoleState","#ff0000",10);
    auto* commands=page("CombatActionConsoleWindow","#00ff00",80);
    auto* selector=page("CombatMagicSelectWindow","#0000ff",150);
    hud->SetProperty("opacity","0.8");
    context->Update();
    auto* target=hud->GetElementById("target");
    check(target && target->GetOffsetWidth()>0,"HUD layout");
    const auto width=target->GetOffsetWidth();
    const auto focus=context->GetFocusElement();
    auto draw=[&](ctl::Mask hidden,unsigned colors){
        ctl::mask=hidden;
        renderer.drawn=0;
        layer::Render(*context);
        check(renderer.drawn==colors,"unexpected submitted layer colours");
        check(hud->IsVisible() && target->GetOffsetWidth()==width &&
              hud->GetProperty<float>("opacity")==.8f && context->GetFocusElement()==focus,
              "visibility, opacity, layout or focus changed");
    };
    draw(0,7);
    draw(ctl::all,0);
    check(!layer::Cursor(*context),"cursor in clean mode");
    draw(ctl::all&~(ctl::bit(Layer::CombatCommands)|ctl::bit(Layer::CombatSelection)|ctl::bit(Layer::MenuPointer)),6);
    check(layer::Cursor(*context),"missing interaction pointer");
    draw(ctl::all&~ctl::bit(Layer::CombatSelection),4);
    draw(ctl::all&~ctl::bit(Layer::CombatCommands),2);
    draw(0,7);
    selector->Close();commands->Close();hud->Close();
    Rml::RemoveContext("frame-layers");Rml::Shutdown();
    std::cout<<"PASS Rml shared-context layer filtering and restoration\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
