#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/viewport.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,const std::filesystem::path& output,int width,int height){
    namespace fs=std::filesystem;using namespace pal4;
    fs::create_directories(output);
    portable::UiReader reader=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        std::ifstream f(original/fs::path(member),std::ios::binary);if(!f)return {};
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});
    };
    test::NativeFrameSession frame;Check(frame.Start(width,height),"picture caption SDK frame");
    rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string(),reader);
    host.Context().SetDimensions({width,height});
    auto full=rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"PictureViewWindow");
    auto preview=rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"picturePreviewWindow");
    const auto capture=[&](portable::ControlPageView& view,const std::string& name){
        Check(frame.Begin(),"picture caption begin");host.Draw([&]{view.Draw(0);});
        auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"picture capture extent");
        if(!name.empty()){
            const auto path=output/(name+".rgba");std::ofstream file(path,std::ios::binary);
            file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(file),"picture capture write");
            std::ofstream(path.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        }
        return pixels;
    };
    const auto original_slot=[&](const char* control){
        host.Context().Update();auto* doc=host.Context().GetDocument(0);Check(doc!=nullptr,"picture document missing");
        auto* owner=doc->QuerySelector("[data-name='"+std::string(control)+"']");Check(owner!=nullptr,"picture control missing");
        Check(owner->GetAttribute<Rml::String>("data-original-art","")=="true","gallery must retain original art");
        Check(owner->QuerySelector(".art-label")==nullptr&&owner->QuerySelector(".picture-entry")==nullptr,"retired caption overlay still present");
        auto* image=owner->QuerySelector("img.normal");Check(image&&image->IsVisible(),"original artwork slot hidden");
    };
    const auto changed=[](const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b){
        unsigned count{};for(std::size_t i=0;i<a.size();i+=4)if(std::abs(int(a[i])-int(b[i]))>5||std::abs(int(a[i+1])-int(b[i+1]))>5||std::abs(int(a[i+2])-int(b[i+2]))>5)++count;return count;
    };
    unsigned full_checks{},thumbnail_checks{},image_changes{};
    full->SetPresented(true);full->SetImageFormatting("Image",2,2);
    // Original files must remain visible through forward/reverse navigation and reopen.
    for(unsigned pass=0;pass<2;++pass){
        std::vector<std::uint8_t> previous;
        for(unsigned n=0;n<10;++n){
            const auto index=pass?9-n:n,record=100+index;
            full->SetFileImage("Image","picture/"+std::string(index<9?"0":"")+std::to_string(index+1)+".PNG");
            full->Update(0);original_slot("Image");
            auto pixels=capture(*full,pass?"":"full-"+std::to_string(record));
            if(!previous.empty()){Check(changed(previous,pixels)>20,"source art selection did not change GPU pixels");++image_changes;}
            previous=std::move(pixels);++full_checks;
        }
        full->SetPresented(false);Check(!full->Snapshot().document_open,"picture full document not retired");
        if(!pass)full->SetPresented(true);
    }
    preview->SetPresented(true);portable::DialogAssets source(reader);
    for(unsigned n=0;n<10;++n){
        const auto name="Img"+std::to_string(n+1);
        preview->SetImage(name,source.Image("imagesets/biaoti2_0.imageset",std::string(n<9?"0":"")+std::to_string(n+1)));
        preview->SetVisible(name,true);
    }
    preview->Update(0);const auto all=capture(*preview,"thumbnails");
    for(unsigned n=0;n<10;++n){
        const auto name="Img"+std::to_string(n+1);original_slot(name.c_str());
        preview->SetVisible(name,false);const auto hidden=capture(*preview,"");
        Check(changed(all,hidden)>1,"original thumbnail has no GPU pixels");++thumbnail_checks;
        preview->SetVisible(name,true);
    }
    preview->SetPresented(false);full.reset();preview.reset();host.Context().Update();
    Check(host.Context().GetNumDocuments()==0,"picture documents leaked after retirement");
    std::ofstream(output/"receipt.json")<<"{\"status\":\"passed\",\"retained_art\":10,\"full_source_image_checks\":"<<full_checks
        <<",\"thumbnail_source_image_checks\":"<<thumbnail_checks<<",\"gpu_image_changes\":"<<image_changes
        <<",\"caption_overlay_absent\":true,\"reopen_and_reverse_selection\":true,\"all_ui_migrated\":false}";

}
}
int main(int argc,char** argv)try{
    Check(argc==4||argc==6,"usage: picture-captions ASSETS ORIGINAL_UI OUTPUT [WIDTH HEIGHT]");
    Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),argc==6?std::stoi(argv[4]):800,argc==6?std::stoi(argv[5]):600);
    std::cout<<"PASS native original gallery art, thumbnails and source navigation\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
