#include "../../ui/rmlui/views/state_image.h"
#include "../../ui/rmlui/views/state_image_transition.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Clock:Rml::SystemInterface {double now{};double GetElapsedTime()override{return now;}};
struct Renderer:Rml::RenderInterface {
    std::map<Rml::TextureHandle,std::vector<Rml::byte>> images;
    std::vector<Rml::byte> drawn;unsigned uploaded{},released{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>)override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle texture)override{if(images.contains(texture))drawn=images.at(texture);}
    void ReleaseGeometry(Rml::CompiledGeometryHandle)override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&,const Rml::String&)override{return 0;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> pixels,Rml::Vector2i)override{const auto id=Rml::TextureHandle(++uploaded);images[id]={pixels.begin(),pixels.end()};return id;}
    void ReleaseTexture(Rml::TextureHandle texture)override{released+=unsigned(images.erase(texture));}
    void EnableScissorRegion(bool)override{}void SetScissorRegion(Rml::Rectanglei)override{}
};
void Pixel(const std::filesystem::path& file,std::array<unsigned char,4> colour){
    std::array<unsigned char,18> header{};header[2]=2;header[12]=header[14]=1;header[16]=32;header[17]=40;
    std::ofstream out(file,std::ios::binary);out.write(reinterpret_cast<const char*>(header.data()),header.size());
    const std::array<unsigned char,4> bgra{colour[2],colour[1],colour[0],colour[3]};out.write(reinterpret_cast<const char*>(bgra.data()),4);
}
}
int main()try{
    const std::array<std::uint8_t,4> red{128,0,0,128},blue{0,0,255,255},empty{};
    std::array<std::uint8_t,4> mixed{};
    pal4::rmlui::detail::BlendStateImages({red,blue,empty,empty},{.5f,.5f,0,0},mixed);
    Check(mixed==std::array<std::uint8_t,4>{64,0,128,192},"translucent coverage is mixed, not source-over darkened");
    using namespace pal4::rmlui::detail;
    const auto directory=std::filesystem::temp_directory_path()/"openpal4-state-image-contract";
    std::filesystem::create_directories(directory);
    Pixel(directory/"0.tga",{255,0,0,255});Pixel(directory/"1.tga",{0,255,0,255});
    Pixel(directory/"2.tga",{0,0,255,255});Pixel(directory/"3.tga",{100,100,100,255});
    Clock clock;Renderer renderer;Rml::SetSystemInterface(&clock);Rml::SetRenderInterface(&renderer);Check(Rml::Initialise(),"initialize");
    auto instancer=CreateStateImageInstancer();Rml::Factory::RegisterElementInstancer("pal4-state-image",instancer.get());
    auto* context=Rml::CreateContext("state-image-tests",{100,100});
    auto* document=context->LoadDocumentFromMemory("<rml><head><style>body{margin:0;} #owner{position:absolute;width:10px;height:10px;} pal4-state-image{display:block;position:absolute;width:100%;height:100%;pointer-events:none;}</style></head><body><div id='owner'><pal4-state-image src-normal='0.tga' src-hover='1.tga' src-pressed='2.tga' src-disabled='3.tga' duration='0.15'/></div></body></rml>",(directory/"test.rml").generic_string());
    Check(document,"load test document");document->Show();auto* owner=document->GetElementById("owner");
    const auto draw=[&](double time){clock.now=time;context->Update();context->Render();};
    draw(0);Check(renderer.drawn==std::vector<Rml::byte>({255,0,0,255}),"normal frame");
    owner->SetPseudoClass("hover",true);draw(0);draw(.075);
    Check(renderer.drawn[0]>=127&&renderer.drawn[0]<=128&&renderer.drawn[1]>=127&&renderer.drawn[3]==255,"hover midpoint must retain opaque coverage");
    owner->SetPseudoClass("active",true);draw(.075);draw(.15);
    Check(renderer.drawn[0]>=63&&renderer.drawn[0]<=64&&renderer.drawn[1]>=63&&renderer.drawn[2]>=127&&renderer.drawn[3]==255,"interrupted transition continuity");
    owner->SetPseudoClass("disabled",true);draw(.15);draw(.31);
    Check(renderer.drawn==std::vector<Rml::byte>({100,100,100,255}),"disabled overrides active");
    const auto uploads=renderer.uploaded;draw(.4);draw(.5);Check(renderer.uploaded==uploads,"steady state must not upload each frame");
    owner->SetPseudoClass("disabled",false);owner->SetPseudoClass("active",false);owner->SetPseudoClass("hover",false);draw(.5);draw(.66);
    Check(renderer.drawn==std::vector<Rml::byte>({255,0,0,255}),"re-enable returns normal");
    owner->SetClass("chosen",true);draw(.66);draw(.82);Check(renderer.drawn==std::vector<Rml::byte>({0,0,255,255}),"selected uses pressed pose");
    document->Close();Rml::RemoveContext("state-image-tests");Rml::Shutdown();
    Check(renderer.images.empty()&&renderer.released==renderer.uploaded,"all transition textures retired");
    for(unsigned i=0;i<4;++i)std::filesystem::remove(directory/(std::to_string(i)+".tga"));std::filesystem::remove(directory);
    std::cout<<"PASS normal/hover/pressed/disabled, interrupted premultiplied blend, selected, steady cache and texture retirement\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
