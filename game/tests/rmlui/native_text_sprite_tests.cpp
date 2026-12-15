#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/poetry_view.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& assets,const std::filesystem::path& output,int width,int height){
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(width,height),"text sprite GPU fixture");
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string());
    auto capture=[&](const std::string& name,auto draw){
        Check(frame.Begin(),"text sprite camera begin");host.Draw(draw);
        auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"text sprite GPU readback");
        std::ofstream raw(output/(name+".rgba"),std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
        Check(bool(raw),"text sprite evidence write");
        std::ofstream(output/(name+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
    };
    for(unsigned index=0;index<2;++index){
        auto poetry=pal4::rmlui::CreatePoetryView(host.Context(),assets.generic_string(),index);
        poetry->SetEnabled(true);poetry->SetPresented(true);
        auto* document=host.Context().GetDocument(0);Rml::ElementList letters,images;
        document->QuerySelectorAll(letters,".poetry-glyph");document->QuerySelectorAll(images,"img");
        Check(letters.size()==28&&images.empty(),"poetry still displays baked glyph images");
        capture("poetry-"+std::to_string(index),[&]{poetry->Draw(0);});
        const auto before=poetry->LetterRectangle(0);poetry->SetLetterAlpha(0,.25f);
        Check(poetry->LetterAlpha(0)==.25f&&before==poetry->LetterRectangle(0),"text migration changed letter alpha/geometry");
        capture("poetry-faded-"+std::to_string(index),[&]{poetry->Draw(0);});
        poetry->SetPresented(false);
    }
    const auto gallery=assets/"layouts/TextSpriteReview.rml";
    if(std::filesystem::exists(gallery)){
        auto* document=host.Context().LoadDocument(gallery.generic_string());Check(document!=nullptr,"text review document");document->Show();
        capture("text-sprite-review",[&]{host.Context().Update();host.Context().Render();});
        document->Close();host.Context().Update();
    }
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","offscreen_gpu":true,"letters":56,"baked_letter_images":0,"alpha_and_geometry_preserved":true,"visual_parity":"pending-user-review"})";
}
}
int main(int argc,char** argv)try{
    Check(argc==3||argc==5,"usage: native-text-sprites ASSETS OUTPUT [WIDTH HEIGHT]");
    const int width=argc==5?std::stoi(argv[3]):800,height=argc==5?std::stoi(argv[4]):600;
    Check(width>=800&&height>=600&&width<=3840&&height<=2160,"unsupported text review viewport");
    Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),width,height);
    std::cout<<"PASS GPU text poems, per-letter opacity and source geometry\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
