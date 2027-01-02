#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/jump_progress_view.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/viewport.h"
#include <RmlUi/Core.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void Near(float actual,float expected){Check(std::abs(actual-expected)<.002f,"jump HUD geometry mismatch");}
struct Renderer final:Rml::RenderInterface {
    unsigned draws{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>) override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle) override{++draws;}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String&) override{size={1,1};return 1;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i) override{return 1;}
    void ReleaseTexture(Rml::TextureHandle) override{}
    void EnableScissorRegion(bool) override{}
    void SetScissorRegion(Rml::Rectanglei) override{}
};
void Run(Rml::Context& context,Renderer& renderer,const std::filesystem::path& source,const std::string& assets){
    bool read_original_layout=false;
    auto page=pal4::rmlui::CreateControlPageView(context,assets,[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        if(member=="layouts/JumpHintWindow.xml")read_original_layout=true;
        std::ifstream file(source/std::filesystem::path(member),std::ios::binary);
        if(!file)return {};
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file),{});
    },"JumpHintWindow",{},pal4::rmlui::RootSizing::source_maximum);
    pal4::rmlui::JumpProgressView progress(page);
    Check(read_original_layout && !progress.Presented(),"original layout not initialized hidden");
    progress.SetCharge(true,0.f);
    const auto initial=page->Rectangle("ImgProgess");
    Near(initial[0],268.f);Near(initial[1],557.f);Near(initial[2],262.f);Near(initial[3],16.f);
    progress.SetCharge(true,.75f);
    const auto charged=page->Rectangle("ImgProgess");
    Near(charged[0],464.5f);Near(charged[1],initial[1]);Near(charged[2],65.5f);Near(charged[3],initial[3]);
    progress.Draw(0.f);
    Check(renderer.draws!=0,"original charge view emitted no geometry");
    const auto rendered=renderer.draws;
    progress.SetCharge(true,1.f);
    const auto full=page->Rectangle("ImgProgess");
    Near(full[0],530.f);Near(full[2],0.f);
    progress.SetCharge(false,1.f);
    progress.Draw(0.f);
    Check(!progress.Presented() && !page->Snapshot().document_open && renderer.draws==rendered,
        "hidden JumpHintWindow retained a document or emitted geometry");
    progress.SetCharge(true,0.f);
    const auto reopened=page->Rectangle("ImgProgess");
    Near(reopened[0],initial[0]);Near(reopened[2],initial[2]);
    const auto* canvas=context.GetDocument(0)->GetElementById("canvas");
    if(canvas && canvas->IsClassSet("viewport-canvas")){
        pal4::rmlui::Session portrait(context,assets);
        portrait.Open("hud",assets+"/layouts/portrait.rml");
        portrait.SetVisible("hud","ImgJumpHint",true);
        auto& marker=portrait.Element("hud","ImgJumpHint");
        auto& hud=portrait.Element("hud","Root");
        unsigned frames{};
        for(auto [w,h]:{std::array{800,600},std::array{1600,900},std::array{3440,1440},
                        std::array{576,768},std::array{3840,2160},std::array{800,600}}){
            context.SetDimensions({w,h});
            const pal4::rmlui::UiViewport viewport(w,h);
            const auto scale=viewport.Scale();
            const auto frame=page->PhysicalRectangle("tiaoyuekuang");
            Near(frame[0]+frame[2]*.5f,w*.5f);
            Near(frame[1]+frame[3],h-23.f*scale);
            Near(frame[2],296.f*scale);
            Near(frame[3],23.f*scale);
            for(float charge:{0.f,.25f,.75f,1.f}){
                progress.SetCharge(true,charge);
                const auto mask=page->PhysicalRectangle("ImgProgess");
                Near(mask[0],frame[0]+(16.f+262.f*charge)*scale);
                Near(mask[1],frame[1]+3.f*scale);
                Near(mask[2],262.f*(1.f-charge)*scale);
                Near(mask[3],16.f*scale);
            }
            portrait.Resize(w,h);
            context.Update();
            const auto offset=hud.GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto root=viewport.ToSource(offset.x,offset.y);
            for(float x:{w*.25f,w*.5f,w*.75f}){
                const auto point=viewport.ToSource(x,h*.3f);
                marker.SetProperty("left",std::to_string(point[0]-root[0])+"dp");
                marker.SetProperty("top",std::to_string(point[1]-root[1])+"dp");
                portrait.AdvanceTime(.21f);
                context.Update();
                const auto position=marker.GetAbsoluteOffset(Rml::BoxArea::Border);
                const auto size=marker.GetBox().GetSize(Rml::BoxArea::Border);
                Near(position.x+size.x*.5f,x);
                Near(position.y,h*.3f);
                Near(size.x,56.f*scale);
                Near(size.y,42.f*scale);
                Rml::ElementList active;
                marker.QuerySelectorAll(active,".sequence-frame-active");
                Check(active.size()==1,"expected exactly one active jump marker frame");
                const auto index=active.front()->GetAttribute<int>("data-sequence-frame",-1);
                Check(index>=0 && index<3,"unexpected jump marker frame");
                frames|=1u<<index;
            }
        }
        Check(frames==7u,"jump marker did not advance through all three frames");
        std::cout<<"PASS adaptive jump marker projection and bottom charge anchors\n";
    }
    progress.SetCharge(false,0.f);
}
}
int main(int argc,char** argv){
    Renderer renderer;Rml::SystemInterface system;bool initialized=false;
    try{
        Check(argc==3,"usage: jump-progress-view-tests ORIGINAL_UI_ROOT CONVERTED_ASSETS");
        Rml::SetRenderInterface(&renderer);Rml::SetSystemInterface(&system);
        Check(Rml::Initialise(),"RmlUi initialization failed");initialized=true;
        auto* context=Rml::CreateContext("jump-progress",{800,600});
        Check(context!=nullptr,"JumpHintWindow context unavailable");
        Run(*context,renderer,argv[1],argv[2]);
        Rml::RemoveContext("jump-progress");Rml::Shutdown();
        std::cout<<"PASS original JumpHintWindow controls, mask geometry, document retirement and reopening\n";
        return 0;
    }catch(const std::exception& e){
        if(initialized)Rml::Shutdown();
        std::cerr<<e.what()<<'\n';return 1;
    }
}
