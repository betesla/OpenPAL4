#include "../../ui/rmlui/views/state_image.h"
#include "../../ui/rmlui/views/state_image_transition.h"
#include "../../ui/rmlui/host/atlas_texture_cache.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Clock:Rml::SystemInterface, pal4::rmlui::AtlasIndexSource {
    pal4::rmlui::AtlasIndex index;
    const pal4::rmlui::AtlasIndex& UiAtlasIndex() const override {return index;}
    double now{};
    double GetElapsedTime()override{return now;}
};
void TestAtlas(){
    using namespace pal4::rmlui;
    AtlasIndex index;
    const std::string line="sprites/a.tga\tsprites/atlas-001.tga\t2\t1\t4\t2\t2\t1\n";
    index.Load("ui/",line+"pal4-ui:imagesets/a.png?7,9,2,1,0\tsprites/atlas-001.tga\t2\t1\t4\t2\t2\t1\r\n");
    auto a=index.Find("ui/sprites/a.tga"), b=index.Find("pal4-ui:imagesets/a.png?7,9,2,1,1");
    Check(a && b && a->logical_width==2 && b->mirror && a->page=="ui/sprites/atlas-001.tga","atlas bindings");
    Check(!index.Find("pal4-ui:imagesets/a.png?7,9,2,1,0,1") && !index.Find("ui/sprites/other.tga"),"effect and legacy fallback");
    struct Page {int width=8,height=4;};
    AtlasTextureCache<Page> cache;
    int reads=0;
    std::weak_ptr<Page> page;
    auto load=[&](const std::string&){++reads;auto p=std::make_shared<Page>();page=p;return p;};
    const auto one=cache.AddRegion(*a,load), two=cache.AddRegion(*b,load);
    Check(reads==1 && one!=two && cache.Find(one)->Map({0,0})==Rml::Vector2f(.25f,.25f)
          && cache.Find(two)->Map({0,1})==Rml::Vector2f(.75f,.75f),"shared page and UV");
    cache.Erase(one);Check(!page.expired(),"live sibling page");
    a->x=4;
    bool rejected=false;
    try{cache.AddRegion(*a,load);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && reads==1,"cached page bounds");
    cache.Erase(two);Check(page.expired(),"last reference releases page");
    for(auto invalid:{line+line,std::string("sprites/a.tga\t../outside.tga\t1\t1\t1\t1\t1\t1\n"),line+"bad"}){
        rejected=false;
        try{index.Load("ui/",invalid);}catch(const std::runtime_error&){rejected=true;}
        Check(rejected,"malformed atlas index accepted");
    }
}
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
    TestAtlas();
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
    document->Close();
    std::filesystem::create_directories(directory/"sprites");
    const auto atlas=directory/"sprites/atlas-000.tga";
    {
        std::array<unsigned char,18> header{};header[2]=2;header[12]=6;header[14]=3;header[16]=32;header[17]=40;
        std::array<unsigned char,6*3*4> pixels{};
        for(int i=0;i<4;++i){pixels[(7+i)*4+2]=50+i;pixels[(7+i)*4+3]=255;}
        std::ofstream file(atlas,std::ios::binary);
        file.write(reinterpret_cast<const char*>(header.data()),header.size());
        file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    }
    std::string keys;
    for(int i=0;i<4;++i)keys+="toolbar/"+std::to_string(i)+".tga\tsprites/atlas-000.tga\t"+std::to_string(i+1)+"\t1\t1\t1\t1\t1\n";
    clock.index.Load(directory.generic_string()+"/",keys);
    auto* packed=context->LoadDocumentFromMemory("<rml><head><style>pal4-state-image{display:block;width:10px;height:10px;}</style></head><body><div id='packed'><pal4-state-image src-normal='toolbar/0.tga' src-hover='toolbar/1.tga' src-pressed='toolbar/2.tga' src-disabled='toolbar/3.tga' duration='0'/></div></body></rml>",(directory/"test.rml").generic_string());
    Check(packed,"packed state document");packed->Show();draw(1);
    Check(renderer.drawn==std::vector<Rml::byte>({50,0,0,255}),"atlas frame zero");
    packed->GetElementById("packed")->SetPseudoClass("disabled",true);draw(1.1);
    Check(renderer.drawn==std::vector<Rml::byte>({53,0,0,255}),"atlas frame three");
    packed->Close();Rml::RemoveContext("state-image-tests");Rml::Shutdown();
    std::filesystem::remove(atlas);std::filesystem::remove(directory/"sprites");
    Check(renderer.images.empty()&&renderer.released==renderer.uploaded,"all transition textures retired");
    for(unsigned i=0;i<4;++i)std::filesystem::remove(directory/(std::to_string(i)+".tga"));std::filesystem::remove(directory);
    std::cout<<"PASS normal/hover/pressed/disabled, interrupted premultiplied blend, selected, steady cache and texture retirement\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
