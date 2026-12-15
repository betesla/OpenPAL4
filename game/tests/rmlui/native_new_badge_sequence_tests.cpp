#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/inventory_view.h"
#include "ui/rmlui/views/property_view.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,const std::filesystem::path& output,int width,int height){
    using namespace pal4;std::filesystem::create_directories(output);
    portable::UiReader reader=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        std::ifstream f(original/std::filesystem::path(member),std::ios::binary);if(!f)return {};
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});
    };
    portable::DialogAssets source(reader);std::array<rmlui::OriginalImagePixels,2> masks;
    for(unsigned i=0;i<2;++i)masks[i]=rmlui::ReadOriginalImage(reader,rmlui::OriginalImageUri(portable::ResolveTutorialImage(source,"jingquedianji0",i?"xinzeng2b":"xinzeng2a")));
    std::vector<std::array<unsigned,2>> samples;
    for(unsigned direction=0;direction<2;++direction)
        for(unsigned y=0;y<65;++y)for(unsigned x=0;x<65;++x){const auto n=(std::size_t(y)*65+x)*4+3;
            const bool a=masks[0].rgba[n]>=26,b=masks[1].rgba[n]>=26;
            if(a!=b&&a==bool(direction)&&samples.size()<4*(direction+1))samples.push_back({x,y});}
    Check(samples.size()==8,"hover source alpha masks must actually differ");
    test::NativeFrameSession frame;Check(frame.Start(width,height),"new badge sequence device");
    rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string(),reader);host.Context().SetDimensions({width,height});
    unsigned hit_checks{};
    for(const bool equipment:{false,true}){
        auto view=equipment?rmlui::CreateEquipmentView(host.Context(),assets.generic_string(),reader):rmlui::CreatePropertyView(host.Context(),assets.generic_string(),reader);
        const std::string control=equipment?"BtnEquipmentClass5":"NewProp",prefix=equipment?"equipment":"property";
        view->SetPresented(true);view->SetEnabled(control,true);view->SetVisible(control,true);view->SetHighlighted(control,true);
        view->SetImage(control,portable::ResolveTutorialImage(source,"jingquedianji0","xinzeng1"));
        auto node=[&]{auto* p=host.Context().GetDocument(0)->QuerySelector("[data-name='"+control+"']");Check(p!=nullptr,"animated source control");return p;};
        auto capture=[&](const std::string& name){Check(frame.Begin(),"new badge sequence frame");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"new badge sequence readback");
            std::ofstream f(output/(prefix+"-"+name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            std::ofstream(output/(prefix+"-"+name+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";return pixels;};
        std::array<std::vector<std::uint8_t>,2> painted;
        constexpr std::array steps{0.f,.16f,.16f,.16f,.16f};constexpr std::array expected{0u,0u,1u,1u,0u};
        for(unsigned step=0;step<steps.size();++step){
            view->Update(steps[step]);auto pixels=capture("step-"+std::to_string(step));const auto index=expected[step];
            auto* button=node();auto* layer=button->QuerySelector(".hover");Check(layer&&layer->IsVisible(),"actual highlighted hover layer is hidden");
            Rml::ElementList images;layer->QuerySelectorAll(images,"[data-sequence-frame]");Check(images.size()==2,"both clean animation frames required");unsigned active{};
            for(auto* image:images){Check(image->GetAttribute<Rml::String>("src","").starts_with("../skins/new-badge-"),"animation restored original word image");if(image->IsVisible()){++active;Check(image->GetAttribute<Rml::String>("data-sequence-frame","")==std::to_string(index),"hover animation did not advance with original timing");}}
            Check(active==1&&button->QuerySelector(".content")->GetInnerRML()=="新","animated badge lost independent live text");
            if(painted[index].empty())painted[index]=std::move(pixels);
            const auto r=view->Rectangle(control);
            for(const auto& point:samples){const float x=(point[0]+.5f)/65,y=(point[1]+.5f)/65;
                // Source XML opts Equipment into precise alpha testing; the
                // Property button deliberately retains rectangular hit testing.
                const bool expected_hit=!equipment||rmlui::OriginalImageAlphaHit(masks[index],x,y);
                const auto hit=view->HitControl(r[0]+point[0]+.5f,r[1]+point[1]+.5f);
                if((hit==control)!=expected_hit)throw std::runtime_error(prefix+" frame "+std::to_string(index)+" pixel "+std::to_string(point[0])+","+std::to_string(point[1])+" expected hit="+std::to_string(expected_hit)+" actual="+hit);
                ++hit_checks;}
        }
        Check(painted[0]!=painted[1],"actual hover-frame GPU images did not change");
        const auto r=view->Rectangle(control);view->PointerMove(r[0]+37,r[1]+43);view->PointerDown();capture("pressed");
        Check(node()->QuerySelector(".pressed")->IsVisible()&&!node()->QuerySelector(".hover")->IsVisible(),"hover sequence covered pressed state");view->PointerUp();
        view->SetEnabled(control,false);view->Update(.32f);capture("disabled");Check(node()->QuerySelector(".disabled")->IsVisible()&&!node()->QuerySelector(".hover")->IsVisible(),"hover sequence covered disabled state");
        view->SetEnabled(control,true);view->SetHighlighted(control,true);view->SetPresented(false);view->SetPresented(true);capture("reopen");
        Check(node()->QuerySelector(".content")->GetInnerRML()=="新"&&node()->QuerySelector(".sequence-frame-active")->GetAttribute<Rml::String>("data-sequence-frame","")=="1","reopen lost sequence phase or live word");
        view.reset();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"new badge sequence document leaked");
    }
    Check(hit_checks==80,"new badge frame hit coverage");
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","inventory_pages":2,"timing_samples_per_page":5,"actual_frame_alpha_hit_checks":40,"source_bounding_hit_checks":40,"independent_live_text":true,"pressed_disabled_priority":true,"reopen_phase":true,"original_hover_dll_oracle":false})";
}
}
int main(int argc,char** argv)try{Check(argc==6,"usage: new-badge-sequence ASSETS ORIGINAL OUTPUT WIDTH HEIGHT");Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),std::stoi(argv[4]),std::stoi(argv[5]));std::cout<<"PASS live new-badge animation, current-frame alpha hit and state priority\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
