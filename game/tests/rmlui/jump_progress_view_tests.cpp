#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/jump_progress_view.h"
#include <RmlUi/Core.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void Near(float actual,float expected){Check(std::abs(actual-expected)<.002f,"original JumpHintWindow geometry mismatch");}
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
