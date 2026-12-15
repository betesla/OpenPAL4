#include "ui/rmlui/host/win32_ui.h"
#include "native_popup_legacy_boundary.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_menu_window.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/popup_menu_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_menu_window_probe.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <tuple>
#include <cmath>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& output,bool legacy){
    Check(!std::filesystem::exists(output),"use a new popup component directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden popup frame");
    RECT client{0,0,800,600};Check(AdjustWindowRect(&client,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,client.right-client.left,client.bottom-client.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"popup client size");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"popup filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\duihuakuang_0.imageset")&&ui.HideMainLayout(),"popup native prerequisites");
    if(legacy){pal4::test::VerifyNativeMenuWindow(ui,frame.camera);ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"legacy popup resource cleanup");std::ofstream receipt(output/"receipt.json");receipt<<R"({"status":"passed","scope":"original CEGUI shared popup regression","original_backend":true,"normal_ui_stop":true,"all_ui_migrated":false})";return;}
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[](int){},[&](auto member){return ui.ReadUiResource(member);}));
    pal4::NativeEventHandlerArray activity([](auto,auto){return 1u;},[](auto,auto,auto)->std::uint8_t{return 0u;});(void)activity.Insert(0xabcdu);
    std::vector<std::tuple<std::string,unsigned,unsigned>> commands;bool reopen{};
    std::unique_ptr<pal4::NativeMenuWindow> menu;menu=std::make_unique<pal4::NativeMenuWindow>(ui,activity,[&](auto name,unsigned a,unsigned b){Check(!menu->Visible()&&!menu->ButtonCount(),"popup command must follow cleanup");commands.emplace_back(name,a,b);if(reopen){menu->AddButton("reopened",7,8,"Reopened",true);menu->Show({320,200});}});
    struct Stop{pal4::NativeCeguiUiSession& ui;std::unique_ptr<pal4::NativeMenuWindow>& menu;~Stop(){if(menu){menu->Close();menu.reset();}ui.Stop();}} stop{ui,menu};
    const auto view=[&]{auto v=ui.UiPresentation()->PopupMenu();Check(bool(v),"popup presentation missing");return v;};
    const auto choices=[&]{menu->AddButton("disabled",0,111,"Disabled",false);menu->AddButton("use_property",0,1234,"Use",true);menu->AddButton("discard_property",0,1234,"Discard",true);menu->Show({400,100});};
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"popup component draw");auto bytes=frame.ReadPixels();std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());Check(bool(file),"popup framebuffer");return bytes;};
    const auto geometry=[&]{Check(menu->LegacyRootAddress()==0&&pal4::rmlui::test::PopupLegacyLayoutAbsent(ui,12),"popup source or dynamic DLL controls remain");
        for(unsigned i=0;i<menu->ButtonCount();++i){const auto modern=view()->Rectangle(i),original=pal4::rmlui::test::PopupSourceButton(400,100,i);for(unsigned j=0;j<4;++j)Check(std::abs(original[j]-modern[j])<.02f,"popup independent source button geometry differs");}
        Check(std::abs(view()->Rectangle({})[3]-94)<.02f,"popup original adjusted panel height");};
    const auto point=[&](float x,float y,bool cancel=false){const auto p=unsigned((int(y)<<16)|int(x));for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);(void)ui.ProcessMouseMessage(frame.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,p);}menu->RethrowEventError();};
    const auto click=[&](unsigned i,bool cancel=false){const auto r=view()->Rectangle(i);point(r[0]+r[2]/2,r[1]+r[3]/2,cancel);};
    const auto key=[&](unsigned vk,unsigned scan){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,vk,1u|(scan<<16));(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,vk,0xc0000001u|(scan<<16));menu->RethrowEventError();};
    choices();geometry();const auto baseline=draw("visible.rgba");click(1,true);Check(commands.empty()&&menu->Visible(),"cancelled popup command");click(0);Check(commands.empty(),"disabled popup command");if(menu->Visible())menu->HideAndCleanup();
    choices();key(VK_DOWN,208);key(VK_RETURN,28);Check(commands.size()==1&&std::get<0>(commands.back())=="discard_property"&&std::get<2>(commands.back())==1234&&!menu->Visible(),"popup original keyboard navigation/payload");
    choices();click(1);Check(commands.size()==2&&std::get<0>(commands.back())=="use_property"&&!menu->Visible(),"popup original mouse command");
    choices();key(VK_ESCAPE,1);Check(commands.size()==2&&!menu->Visible(),"popup Escape dismiss");choices();point(20,20);Check(!menu->Visible()&&commands.size()==2,"popup outside click dismiss");
    choices();view()->PointerMove(799,599);Check(draw("reopened.rgba")==baseline,"popup exact reopen pixels");reopen=true;click(1);Check(menu->Visible()&&menu->ButtonCount()==1&&view()->Snapshot().entries[0].text=="Reopened","popup callback reopens safely");reopen=false;click(0);Check(commands.size()==4&&std::get<0>(commands.back())=="reopened"&&std::get<1>(commands.back())==7&&std::get<2>(commands.back())==8,"popup reopened command payload");
    for(unsigned i=0;i<12;++i)menu->AddButton("grow",i,42,std::string(180,'x'),true);menu->Show({200,100});click(2);Check(commands.size()==5&&std::get<0>(commands.back())=="grow"&&std::get<1>(commands.back())==2,"popup retained headers after record growth");
    menu->AddButton("disabled",0,0,"Unavailable",false);menu->Show({300,100});key(VK_RETURN,28);Check(!menu->Visible()&&commands.size()==5,"all-disabled popup Enter dismiss");
    menu->AddButton("last",0,0,"Last",true);menu->Show({300,100});
    const auto held_box=view()->Rectangle(0);view()->PointerMove(held_box[0]+held_box[2]/2,held_box[1]+held_box[3]/2);view()->PointerDown();
    pal4::NativeMenuWindow* sibling_owner{};pal4::NativeMenuWindow sibling(ui,activity,[&](auto name,unsigned a,unsigned b){Check(sibling_owner&&!sibling_owner->Visible()&&!sibling_owner->ButtonCount(),"sibling popup closes before dispatch");commands.emplace_back(name,a,b);});sibling_owner=&sibling;
    Check(sibling.FrameAddress()==menu->FrameAddress(),"popup facades must share original identity");sibling.AddButton("sibling",91,92,"Other page",true);sibling.Show({300,100});view()->PointerUp();Check(commands.size()==5,"old popup press reached replacement owner");menu->HideAndCleanup();Check(sibling.Visible()&&!menu->Visible(),"inactive owner hide dismissed active popup");menu->Close();
    const auto sibling_box=view()->Rectangle(0);view()->PointerMove(sibling_box[0]+sibling_box[2]/2,sibling_box[1]+sibling_box[3]/2);view()->PointerDown();view()->PointerUp();sibling.RethrowEventError();Check(commands.size()==6&&std::get<0>(commands.back())=="sibling"&&std::get<1>(commands.back())==91&&std::get<2>(commands.back())==92,"popup owner handoff routed wrong payload");sibling.Close();
    std::unique_ptr<pal4::NativeMenuWindow> retiring;
    retiring=std::make_unique<pal4::NativeMenuWindow>(ui,activity,[&](auto name,unsigned a,unsigned b){commands.emplace_back(name,a,b);retiring->Close();retiring.reset();});
    retiring->AddButton("retire",41,42,"Retire owner",true);retiring->Show({300,100});const auto held_view=view();const auto retire_box=held_view->Rectangle(0);held_view->PointerMove(retire_box[0]+retire_box[2]/2,retire_box[1]+retire_box[3]/2);held_view->PointerDown();held_view->PointerUp();
    Check(!retiring&&commands.size()==7&&std::get<0>(commands.back())=="retire"&&!held_view->Snapshot().document_open&&pal4::rmlui::test::PopupLegacyLayoutAbsent(ui,12),"popup callback owner retirement or resource release");
    Check(activity.Size()==1&&activity.GetLast()==0xabcdu,"popup parent activity changed");menu->Close();menu.reset();ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"popup normal UI shutdown");
    std::ofstream receipt(output/"receipt.json");receipt<<R"({"status":"passed","scope":"native RmlUi shared popup component","source_geometry":true,"legacy_layout_absent":true,"owner_replacement_cancels_press":true,"callback_owner_retirement":true,"legacy_root_hidden":true,"disabled_and_cancel":true,"keyboard_mouse_original_commands":true,"close_before_dispatch":true,"callback_reopen":true,"record_growth_and_shared_owners":true,"outside_and_escape_dismiss":true,"parent_activity_preserved":true,"reopen_pixel_restoration":true,"normal_ui_stop":true,"actual_gameplay_actions":false,"all_ui_migrated":false})";
}
}
int CppMain(int argc,char** argv)try{Check(argc==4||(argc==5&&std::string_view(argv[4])=="--legacy"),"usage: popup-menu-tests GAME_ROOT ASSETS OUTPUT [--legacy]");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]),argc==5);desktop.Check("native popup component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

int main(int argc,char** argv){SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);__try{return CppMain(argc,argv);}
    __except(EXCEPTION_EXECUTE_HANDLER){std::cerr<<"popup original DLL SEH failure "<<std::hex<<GetExceptionCode()<<'\n';return 2;}}
