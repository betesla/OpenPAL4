#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/menu_views.h"
#include "ui/rmlui/views/viewport.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <stdexcept>
namespace {
void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
void Run(const std::filesystem::path& assets,const std::filesystem::path& output){
    constexpr int width=1920,height=1080;
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(width,height),"wide layout SDK fixture");
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string());
    auto menu=pal4::rmlui::CreateMainMenuView(host.Context(),assets.generic_string());menu->SetSettingsAvailable(true);
    const auto capture=[&](const char* name){
        Check(frame.Begin(),"wide layout camera begin");host.Draw([&]{menu->Draw(0);});const auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"wide layout actual texture readback");
        const auto file=output/(std::string(name)+".rgba");std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"wide layout capture");
        std::ofstream info(file.string()+".json");info<<"{\"width\":"<<width<<",\"height\":"<<height<<",\"offscreen_gpu\":true}";
    };
    capture("main-menu-wide");
    const auto find=[&](const char* name){auto* e=host.Context().GetDocument(0)->QuerySelector(Rml::String("[data-name=\"")+name+"\"]");Check(e!=nullptr,"wide layout control");return e;};
    const auto check_pixel=[](float a,float b){Check(std::abs(a-b)<.51f,"wide GPU viewport anchor mismatch");};
    const auto root=find("Root")->GetBox().GetSize(Rml::BoxArea::Border);check_pixel(root.x,width);check_pixel(root.y,height);
    for(const auto name:{"youshang","youxia"}){auto* e=find(name);check_pixel(e->GetAbsoluteOffset(Rml::BoxArea::Border).x+e->GetBox().GetSize(Rml::BoxArea::Border).x,width);}
    auto* logo=find("logo");check_pixel(logo->GetAbsoluteOffset(Rml::BoxArea::Border).x+logo->GetBox().GetSize(Rml::BoxArea::Border).x/2,width/2.f);
    auto* shared=find("BtnPicture");const auto shared_position=shared->GetAbsoluteOffset(Rml::BoxArea::Border),shared_size=shared->GetBox().GetSize(Rml::BoxArea::Border);
    menu->SetAlternateMode(true);capture("main-menu-picture-shift");
    Check(shared_position==shared->GetAbsoluteOffset(Rml::BoxArea::Border)&&shared_size==shared->GetBox().GetSize(Rml::BoxArea::Border),"Shift moved the shared menu entry");
    menu->SetAlternateMode(false);
    auto* button=find("BtnNewGame");const auto p=button->GetAbsoluteOffset(Rml::BoxArea::Border),size=button->GetBox().GetSize(Rml::BoxArea::Border);
    const auto source=pal4::rmlui::UiViewport(width,height).ToSource(p.x+size.x/2,p.y+size.y/2);Check(source[0]<0,"wide left button was still inside centered source canvas");
    menu->PointerMove(source[0],source[1]);menu->PointerDown();capture("main-menu-wide-pressed");menu->PointerCancel();Check(!menu->TakeAction(),"pressed preview started a game");
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","actual_gpu_viewport":[1920,1080],"offscreen_gpu":true,"client_resize_test":false,"frame_reaches_edges":true,"logo_centered":true,"negative_source_pointer":true})";
}
}
int main(int argc,char** argv)try{Check(argc==3,"usage: native-main-layout ASSETS OUTPUT");Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]));std::cout<<"PASS actual wide GPU menu viewport, edge frame, centered logo and outside-source input\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
