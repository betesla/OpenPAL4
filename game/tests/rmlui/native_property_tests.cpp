#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/property_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cmath>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new Property component directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Property component");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Property filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"Property original resource binding");
    {
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
        auto view=pal4::rmlui::CreatePropertyView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);});
        unsigned actions{},categories{},hovers{};int category=-1;
        view->BindInput([&](const auto& event){using Kind=pal4::portable::PropertyPointerEvent::Kind;if(event.kind==Kind::activate)++actions;if(event.kind==Kind::category){++categories;category=event.index;}if(event.kind==Kind::hover)++hovers;});
        std::vector<pal4::portable::PropertyRow> rows;for(unsigned i=0;i<20;++i)rows.push_back({i+100,"Property","85"});
        view->SetVisible("PropertyLeftArrowButton",false);view->SetVisible("PropertyRightArrowButton",false);
        view->SetText("PropertyDescription","Original description, <dc1>red text</dc1> and wrapping.");
        view->SetText("PropertyProp","Effect text");
        view->SetRows(rows);view->SetPresented(true);view->SetHover(0,false);
        auto s=view->Snapshot();Check(s.rows.size()==20&&s.area==std::array<float,4>{28,191,2,274}&&s.columns==std::array<float,2>{153,122}&&s.row_height==27&&s.page_size==163&&s.maximum==377,"Property original DLL geometry");
        const auto r=view->Rectangle("PropertyList");Check(r==std::array<float,4>{377,35,306,189},"Property source list placement");
        const auto draw=[&](const char* name){Check(frame.Begin(),"Property component frame");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Property framebuffer");std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());return pixels;};
        const auto baseline=draw("visible.rgba");
        view->PointerMove(410,76);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!actions,"Property cancelled row activation");
        view->PointerDown();view->PointerUp();Check(actions==1&&view->HoveredSequence()==100&&view->Snapshot().selected==0,"Property actual row click sequence");
        view->PointerMove(410,105);Check(view->HoveredSequence()==101&&hovers>=2,"Property row hover callback");
        view->SetHover(19,true);Check(view->Snapshot().scroll==377&&view->HoveredSequence()==119,"Property keyboard ensure visible");
        view->SetScroll(-50);Check(view->Snapshot().scroll==0,"Property scroll lower bound");view->SetScroll(900);Check(view->Snapshot().scroll==377,"Property scroll upper bound");
        view->SetScroll(0);view->PointerMove(667,210);view->PointerDown();view->PointerUp();Check(view->Snapshot().scroll>0&&actions==1,"Property scrollbar does not activate row");
        view->SetScroll(0);view->PointerMove(410,76);view->PointerDown();view->SetRows(std::span(rows).first(1));view->PointerUp();Check(actions==1&&!view->HoveredSequence(),"Property row rebuild invalidates press");
        const auto b=view->Rectangle("PropCure");view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!categories,"Property cancelled category");
        view->PointerDown();view->PointerUp();Check(categories==1&&category==0,"Property category semantic identity");
        view->SetEnabled("PropCure",false);view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(categories==1,"Property disabled category input");view->SetEnabled("PropCure",true);
        unsigned releases{},categories_at_release{};view->BindPointerRelease([&](const auto& event){if(event.control=="PropCure"){++releases;categories_at_release=categories;}});
        view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(releases==1&&categories_at_release==categories,"Property activation precedes captured release");
        const auto before_cancel=categories;view->PointerDown();view->PointerCancel(true);view->PointerUp();Check(releases==2&&categories==before_cancel,"Property explicit cancel retains only raw release");
        view->PointerDown();view->PointerCancel();view->PointerUp();Check(releases==2&&categories==before_cancel,"Property lost capture suppresses release");
        view->PointerDown();unsigned new_releases{};view->BindPointerRelease([&](const auto&){++new_releases;});view->PointerUp();Check(!new_releases,"Property stale release reached replacement owner");
        view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(new_releases==1,"Property replacement receives fresh release");view->BindPointerRelease({});
        view->SetRows(rows);view->SetHover(0,false);view->PointerMove(799,599);view->SetPresented(false);Check(!view->Snapshot().document_open,"Property closes its document");
        view->SetPresented(true);Check(draw("reopened.rgba")==baseline,"Property exact reopen pixels");
        view->SetRows({});view->SetText("PropertyDescription","");view->SetText("PropertyProp","");Check(!view->HoveredSequence()&&view->Snapshot().rows.empty()&&view->Snapshot().scroll==0,"Property empty list reset");
        view->SetPresented(false);view->BindInput({});view.reset();
    }
    ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"Property normal UI stop");
    std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","scope":"Property view component","source_geometry":true,"row_sequence_and_hover":true,"category_identity":true,"disabled_and_cancel":true,"scroll_and_capture":true,"rebuild_invalidates_press":true,"empty_list_reset":true,"reopen_pixel_restoration":true,"normal_ui_stop":true,"source_release_order":true,"cancel_raw_release":true,"release_owner_replacement":true,"actual_gameplay_actions":false,"original_visual_parity":false,"all_ui_migrated":false})";Check(bool(report),"Property component receipt");
}
}
int CppMain(int argc,char** argv)try{Check(argc==4,"usage: property-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Property view component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
int main(int argc,char** argv){SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);__try{return CppMain(argc,argv);}__except(EXCEPTION_EXECUTE_HANDLER){std::cerr<<"Property component DLL exception "<<std::hex<<GetExceptionCode()<<'\n';return 2;}}
