#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/control_page_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cmath>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"new Mission component output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Mission component");struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"Mission component filesystem");pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"Mission component resources");
    {pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});auto view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"MissionWindow");
    unsigned clicks{},hovers{};int activated=-1;view->BindInput([&](const auto& e){if(e.control=="List"){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate){++clicks;activated=e.row;}else ++hovers;}});
    view->SetInputBlocker("ImgDisusedMask",true);view->SetVisible("ImgDisusedMask",false);view->SetVisible("PanelScenario",false);view->SetVisible("PanelPicture",true);view->SetVisible("PanelDesc",true);view->SetVisible("ListWindow",true);
    view->SetListColumn("List","Mission",.9f,false);view->SetListColumn("ListStory","Chapter",.9f,false);
    std::vector<pal4::portable::ControlListRow> tasks;for(unsigned i=0;i<30;++i)tasks.push_back({i+1,"Mission "+std::to_string(i),i%2==0,false});view->SetListRows("List",tasks);view->SetText("EditDescription","Original <dc1>task</dc1> details.");view->SetPresented(true);view->SetListHover("List",0);
    const auto state=view->ListSnapshot("List");Check(state.area==std::array<float,4>{6,463,2,268}&&state.column_width==270&&state.page_size==457&&state.heights[0]==27&&state.maximum==353,"Mission DLL plain geometry");
    const auto draw=[&](const char* name){Check(frame.Begin(),"Mission component frame");host.Draw([&]{view->Draw(0);});const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Mission framebuffer");std::ofstream f(out/name,std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"Mission capture");return pixels;};
    const auto baseline=draw("tasks.rgba");tasks[0].dimmed=false;view->SetListRows("List",tasks);view->SetListHover("List",0);Check(draw("task-availability.rgba")!=baseline,"Mission source availability changes actual pixels");tasks[0].dimmed=true;view->SetListRows("List",tasks);view->SetListHover("List",0);Check(draw("task-restored.rgba")==baseline,"Mission availability restores pixels");
    const auto r=view->Rectangle("List");view->PointerMove(r[0]+20,r[1]+12);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!clicks,"Mission row cancelled");view->PointerDown();view->PointerUp();Check(clicks==1&&activated==0,"Mission row synchronous identity");
    view->SetListHover("List",29,true);Check(view->ListSnapshot("List").scroll==353,"Mission last row ensure visible");view->SetListScroll("List",-1);Check(view->ListSnapshot("List").scroll==0,"Mission scroll clamp");
    view->PointerMove(r[0]+20,r[1]+12);view->PointerDown();view->SetListRows("List",{});view->PointerUp();Check(clicks==1&&view->ListSnapshot("List").hover==-1,"Mission row replacement invalidates press");
    std::vector<pal4::portable::ControlListRow> chapters{{100,"Chapter <dc1>original</dc1> description.",false,true},{200,std::string(4000,'W'),false,true}};view->SetListRows("ListStory",chapters);view->SetVisible("PanelScenario",true);view->SetVisible("PanelPicture",false);view->SetVisible("PanelDesc",false);
    const auto story=view->ListSnapshot("ListStory");{std::ofstream metrics(out/"list-metrics.json");metrics<<"{\"rich_long_height\":"<<story.heights[1]<<"}";}Check(story.area==std::array<float,4>{2,459,2,268}&&story.page_size==457&&story.heights[0]==457&&story.heights[1]>457&&std::fmod(story.heights[1],457)==0,"Mission DLL rich page extent");
    const auto chapter=draw("chapters.rgba");view->SetListScroll("ListStory",100);Check(draw("chapters-scroll.rgba")!=chapter,"Mission rich scroll actual pixels");view->SetListScroll("ListStory",0);Check(draw("chapters-restored.rgba")==chapter,"Mission rich scroll restores pixels");
    view->ScrollListRow("ListStory",1,true);Check(view->ListSnapshot("ListStory").scroll==457,"Mission chapter row top");view->SetListScroll("ListStory",0);view->PointerMove(799,599);view->PointerCancel();view->SetPresented(false);Check(!view->Snapshot().document_open,"Mission closed document");view->SetPresented(true);Check(draw("chapters-reopened.rgba")==chapter,"Mission reopened rich pixels");view->SetPresented(false);view->BindInput({});view.reset();}
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Mission normal UI stop");std::ofstream f(out/"receipt.json");f<<R"({"status":"passed","scope":"Mission presentation component","plain_geometry":true,"rich_page_extent":true,"availability_pixels":true,"row_identity_and_cancel":true,"rebuild_invalidates_press":true,"scroll_and_reopen_pixels":true,"normal_ui_stop":true,"actual_game_actions":false,"original_visual_parity":false})";Check(bool(f),"Mission component receipt");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: mission-view-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Mission view component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
