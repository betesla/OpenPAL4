#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
#include <fstream>
#include <iomanip>

namespace pal4::rmlui::test {
// Actual title input and production menu owners; no direct controller calls.
class NativePictureMenuSmoke final {
    unsigned stage_{},due_{},start_{},index_{9},views_{},post_{};
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void Click(HWND window,const std::array<float,4>& r,bool cancel=false){
        const auto point=SmokeSourcePoint(window,r[0]+r[2]/2,r[1]+r[3]/2);
        Check(PostMessageW(window,WM_MOUSEMOVE,0,point)&&PostMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,point),"picture ordinary pointer down");
        if(cancel)Check(PostMessageW(window,WM_CANCELMODE,0,0),"picture pointer cancellation");
        Check(PostMessageW(window,WM_LBUTTONUP,0,point),"picture ordinary pointer up");
    }
    static std::string Filename(unsigned i){return (i<9?"0":"")+std::to_string(i+1)+".png";}
    static void OpenSelectedPicture(HWND window){
        Check(PostMessageW(window,WM_KEYDOWN,VK_SHIFT,1u|(42u<<16)),"picture ordinary Shift press");
        QueueSmokeKey(window,VK_RETURN,28);
        Check(PostMessageW(window,WM_KEYUP,VK_SHIFT,0xc0000001u|(42u<<16)),"picture ordinary Shift release");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(!start_)start_=frame;
        if(frame-start_>500u)throw std::runtime_error("picture menu workflow timed out; see picture-progress.json");
        const auto preview=o.presentation->PicturePreview(),full=o.presentation->PictureView();
        const bool previewing=preview&&preview->Presented(),viewing=full&&full->Presented();
        {std::ofstream p(output/"picture-progress.json");p<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"menu\":"<<o.menu<<",\"preview\":"<<previewing<<",\"full\":"<<viewing<<",\"index\":"<<index_<<'}';}
        if(frame<due_)return false;due_=frame+2;
        if(stage_==0&&o.menu&&!o.loading){
            for(unsigned i=0;i<7;++i)QueueSmokeKey(o.window,VK_DOWN,208);
            OpenSelectedPicture(o.window);stage_=1;return false;
        }
        if(stage_==1&&previewing){
            Check(!viewing&&!o.menu,"source picture preview must replace main menu");
            for(unsigned i=0;i<10;++i){const auto name="Img"+std::to_string(i+1);Check(preview->IsEnabled(name),"source PreviewInfo picture unavailable");Check(preview->Snapshot().controls.at(name).variant==100u+i,"thumbnail semantic record variant");}
            const auto r=preview->Rectangle("Img10");Check(PostMessageW(o.window,WM_MOUSEMOVE,0,SmokeSourcePoint(o.window,r[0]+r[2]/2,r[1]+r[3]/2)),"picture hover input");stage_=2;return false;
        }
        if(stage_==2&&previewing){
            Check(preview->Snapshot().controls.at("StaticInfo").text==std::string("\xe5\x8e\x9f\xe7\x94\xbb")+"10","source picture hover caption");
            capture(output/"picture-preview.rgba");Click(o.window,preview->Rectangle("Img10"),true);stage_=3;return false;
        }
        if(stage_==3){Check(previewing&&!viewing,"cancelled thumbnail must not open picture");Click(o.window,preview->Rectangle("Img10"));stage_=4;return false;}
        if(stage_==4&&viewing){
            Check(!previewing&&!o.menu,"full picture must replace preview");const auto state=full->Snapshot();
            Check(state.controls.at("Image").image&&state.controls.at("Image").image->find("picture/"+Filename(index_))!=std::string::npos,"full view source image record");
            Check(state.controls.at("Image").variant==100u+index_,"full view semantic record variant");
            Check(full->IsEnabled("BtnLeft")==bool(index_)&&full->IsEnabled("BtnRight")==bool(index_<9),"source picture navigation boundary");
            Check(state.controls.at("Image").image_format==std::optional{std::array<unsigned,2>{2,2}},"source full picture must retain natural centred image format");
            ++views_;
            if(index_==9)capture(output/"picture-last.rgba");
            if(index_){--index_;Click(o.window,full->Rectangle("BtnLeft"));return false;}
            capture(output/"picture-first.rgba");QueueSmokeKey(o.window,VK_RIGHT,205);QueueSmokeKey(o.window,VK_RETURN,28);stage_=9;return false;
        }
        if(stage_==9&&viewing){Check(full->Snapshot().controls.at("Image").image->find("picture/02.png")!=std::string::npos,"original full-picture Right/Enter navigation");QueueSmokeKey(o.window,VK_LEFT,203);QueueSmokeKey(o.window,VK_RETURN,28);stage_=10;return false;}
        if(stage_==10&&viewing){Check(full->Snapshot().controls.at("Image").image->find("picture/01.png")!=std::string::npos,"original full-picture Left/Enter navigation");Click(o.window,full->Rectangle("BtnRight"));stage_=11;return false;}
        if(stage_==11&&viewing){Check(full->Snapshot().controls.at("Image").image->find("picture/02.png")!=std::string::npos,"source pointer Right advances picture");QueueSmokeKey(o.window,VK_LEFT,203);QueueSmokeKey(o.window,VK_RETURN,28);stage_=12;return false;}
        if(stage_==12&&viewing){Check(full->Snapshot().controls.at("Image").image->find("picture/01.png")!=std::string::npos,"pointer release must synchronize source navigation before Left/Enter");QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=5;return false;}
        if(stage_==5&&previewing){
            Check(!viewing&&!full->Snapshot().document_open,"full picture close must release document");
            Check(preview->Snapshot().controls.at("StaticInfo").text==std::string("\xe5\x8e\x9f\xe7\x94\xbb")+"1","full picture return must restore preview selection");
            Click(o.window,preview->Rectangle("BtnClose"));stage_=6;return false;
        }
        if(stage_==6&&o.menu){Check(!previewing&&!viewing&&!preview->Snapshot().document_open&&!full->Snapshot().document_open,"picture pages must release documents on menu return");capture(output/"picture-menu-return.rgba");OpenSelectedPicture(o.window);stage_=7;return false;}
        if(stage_==7&&previewing){QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=8;return false;}
        if(stage_==8&&o.menu){
            Check(!previewing&&!viewing&&!preview->Snapshot().document_open&&!full->Snapshot().document_open,"reopened picture pages must release documents");if(++post_<10u)return false;
            std::ofstream r(output/"gameplay.json");r<<"{\"status\":\"passed\",\"scope\":\"actual title picture preview and full view\",\"menu_backend\":\"rmlui\",\"picture_backend\":\"rmlui\",\"ordinary_keyboard_input\":true,\"ordinary_pointer_input\":true,\"original_records\":"<<views_<<",\"source_caption\":true,\"pointer_cancel\":true,\"source_image_files\":true,\"source_navigation_bounds\":true,\"source_image_centring\":true,\"full_view_keyboard_navigation\":true,\"pointer_keyboard_navigation\":true,\"menu_return_and_reopen\":true,\"documents_released\":true,\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";r.close();Check(bool(r),"picture menu receipt");return true;
        }
        return false;
    }
};
}
