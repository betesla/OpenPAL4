#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/native_ui_sound_player.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/game/control_page_view.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
using Log=std::vector<std::string>;
void Legacy(const std::filesystem::path& root,Log& order){
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"legacy feedback session");
    const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    pal4::NativeUiSoundPlayer sound(module,[&](auto file,auto flag){Check(flag==1,"legacy feedback playback gate");order.emplace_back(file);});
    Check(ui.LoadOriginalPuzzleFont(root)&&ui.InitializeWidgetRendering(root),"legacy feedback font and factory");
    for(const auto* skin:{"OiramLook","biaoti_0","biaoti2_0","biaoti3_0","gy_0"})
        Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+skin+".imageset").c_str()),"explicit legacy Main skin");
    Check(ui.LoadOriginalMainLayout()&&ui.ShowMainLayout(),"legacy feedback Main resources");
    {
    auto* manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    pal4::detail::NativeString name(module,"MainWindow/BtnNewGame");
    auto* button=pal4::detail::Export<void* (__thiscall*)(void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data());
    const auto position=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(reinterpret_cast<unsigned>(button));
    auto* system=reinterpret_cast<void*>(ui.SystemAddress());
    const auto move=pal4::detail::Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z");
    const auto down=pal4::detail::Export<bool (__thiscall*)(void*,unsigned)>(module,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto up=pal4::detail::Export<bool (__thiscall*)(void*,unsigned)>(module,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    ui.BindMainMenuCommandHandler([&](int index){Check(index==0,"legacy Main callback identity");order.emplace_back("command");Check(ui.HideMainLayout(),"legacy callback can close its page");});
    // Source-derived button geometry. A scan finds an opaque original hit,
    // including precise-image buttons, without relying on a screenshot.
    bool clicked{};
    const auto address=reinterpret_cast<std::uintptr_t>(button);
    const auto width=*reinterpret_cast<const float*>(address+268u),height=*reinterpret_cast<const float*>(address+272u);
    for(float y=position.y+2;y<position.y+height&&!clicked;y+=5)for(float x=position.x+2;x<position.x+width&&!clicked;x+=5){
        (void)move(system,x,y);(void)down(system,0);(void)up(system,0);clicked=!order.empty();
    }
    ui.RethrowMainMenuCommandError();sound.RethrowCallbackError();
    Check(order==Log{"command","wa01.wav"},"original button sound occurs after callback closes page");
    } // Borrowed DLL strings retire while their module is still live.
    ui.BindMainMenuCommandHandler({});sound.Close();ui.Stop();
}
void Modern(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out,pal4::test::NativeFrameSession& frame,const Log& reference){
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.PrepareUiResourceAccess(root),"modern feedback source session");
    Log order;
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](int n){Check(n==0,"modern menu callback identity");order.emplace_back("command");Check(ui.HideMainLayout(),"modern command can close menu");},[&](auto member){return ui.ReadUiResource(member);}));
    auto* platform=ui.UiPresentation();
    platform->BindControlFeedback([&](pal4::SoundEvent event){order.emplace_back(pal4::DefaultUiSoundFile(event));});
    Check(ui.ShowMainLayout(),"modern feedback Main show");
    Check(platform->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_KEYDOWN,VK_RETURN,0),"modern ordinary Enter");
    Check(order==reference,"modern Main preserves DLL callback-before-sound order");order.clear();
    {auto view=platform->CreateShopSelector();view->SetPresented(true);
    pal4::portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    std::string button;for(const auto& c:source.ControlTree("TradeSelectWindow"))if(c.type=="OiramLook/Button"){button=c.name;break;}
    Check(!button.empty(),"source selector has a button");view->SetEnabled(button,true);view->SetVisible(button,true);
    const auto rectangle=view->Rectangle(button);float px{},py{};bool hit{};
    for(float y=rectangle[1]+2;y<rectangle[1]+rectangle[3]&&!hit;y+=2)for(float x=rectangle[0]+2;x<rectangle[0]+rectangle[2]&&!hit;x+=2)if(view->HitControl(x,y)==button){px=x;py=y;hit=true;}
    Check(hit,"source button precise hit found");
    unsigned calls{};view->BindInput([&](const auto& event){if(event.kind==pal4::portable::ControlPointerEvent::Kind::activate){++calls;order.emplace_back("command");}});
    const auto click=[&]{view->PointerMove(px,py);view->PointerDown();view->PointerUp();};
    click();Check(order==reference&&calls==1,"ordinary scalar callback then click sound");order.clear();
    view->SetEnabled(button,false);click();Check(order==Log{"wa05.wav"}&&calls==1,"disabled source button denies without business callback");order.clear();
    view->SetControlFeedbackPolicy(button,pal4::ControlFeedbackPolicy::denied_as_click);click();Check(order==Log{"wa01.wav"},"source adapter can remap denied feedback");order.clear();
    view->SetEnabled(button,true);click();Check(order==Log{"command"},"denied-only sink ignores successful click sound");order.clear();
    view->SetControlFeedbackPolicy(button,pal4::ControlFeedbackPolicy::silent);click();Check(order==Log{"command"},"explicit silent source sink");order.clear();
    view->SetControlFeedbackPolicy(button,pal4::ControlFeedbackPolicy::normal);
    view->PointerMove(px,py);view->PointerDown();view->PointerCancel();Check(order.empty(),"cancel is silent");
    view->BindInput([&](const auto& event){if(event.kind==pal4::portable::ControlPointerEvent::Kind::activate){order.emplace_back("command");view->SetPresented(false);}});
    click();Check(order==reference&&!view->Presented(),"closing scalar callback preserves post-callback sound");order.clear();
    view->SetPresented(true);view->SetPresented(false);Check(order.empty(),"reopening does not synthesize feedback");}
    {auto view=platform->CreateCombatMagicSelector();view->SetPresented(true);
    pal4::portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});std::string list;
    for(const auto& c:source.ControlTree("CombatMagicSelectWindow"))if(c.type.ends_with("MultiColumnList")){list=c.name;break;}
    Check(!list.empty(),"source combat selector list");view->SetListColumn(list,"",.9f,false);view->SetListRows(list,std::array{pal4::portable::ControlListRow{1,"feedback row"}});view->SetListSelected(list,0);view->Update(0);
    Check(order.empty(),"programmatic selection is silent");
    const auto rectangle=view->Rectangle(list);const auto state=view->ListSnapshot(list);
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)order.emplace_back("row");});
    const auto click=[&]{view->PointerMove(rectangle[0]+state.area[2]+4,rectangle[1]+state.area[0]+4);view->PointerDown();view->PointerUp();};
    click();Check(order==Log{"row","wa02.wav"},"list click emits selected feedback after actual callback");order.clear();
    click();Check(order==Log{"row","wa02.wav"},"repeated selected-row click retains original feedback");order.clear();
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate){order.emplace_back("row");view->SetListSelected(list,-1);}});click();Check(order==Log{"row"},"callback clearing selection suppresses list sound");view->SetPresented(false);}
    Check(!ui.ResourceLoads()&&!ui.TextureLoads()&&!ui.GlyphTextureCreates()&&!ui.RenderCalls(),"feedback needs no DLL resource or rendering path");
    platform->BindControlFeedback({});ui.Stop();
    std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"original_callback_order\":true,\"main\":true,\"source_scalar\":true,\"disabled_denial\":true,\"explicit_policies\":true,\"selection_click\":true,\"programmatic_selection_silent\":true,\"close_cancel_reopen\":true,\"legacy_asset_loads\":0,\"actual_audio\":false,\"all_ui_migrated\":false}";
}
}
int main(int argc,char** argv)try{
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"feedback GAME_ROOT ASSETS NEW_OUTPUT");
    pal4::test::NativeDesktopObservation desktop;const auto out=std::filesystem::absolute(argv[3]);Check(!std::filesystem::exists(out),"new feedback output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden feedback host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"feedback filesystem");
    Log reference;Legacy(argv[1],reference);Modern(argv[1],argv[2],out,frame,reference);desktop.Check("control feedback");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
