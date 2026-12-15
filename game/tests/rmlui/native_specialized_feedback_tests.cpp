#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/native_ui_sound_player.h"
#include "ui/game/native_common_dialog_cache.h"
#include "ui/game/native_menu_window.h"
#include "core/scripting/native_event_handler_array.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/game/property_view.h"
#include "ui/game/inventory_view.h"
#include "ui/game/role_state_view.h"
#include "ui/game/role_selector_view.h"
#include "ui/game/popup_menu_view.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
using Log=std::vector<std::string>;
using Traces=std::array<Log,6>;
void Check(bool v,const char* why){if(!v){std::cerr<<why<<std::endl;throw std::runtime_error(why);}}
Traces Prompts(pal4::NativeCeguiUiSession& ui,const std::filesystem::path& root,pal4::test::NativeFrameSession& frame,Log& order){
    pal4::NativeCommonDialogCache cache(GetModuleHandleW(L"CEGUIBase.dll"),ui,root);Traces traces;
    for(unsigned kind=0;kind<2;++kind){auto box=cache.Acquire(kind?pal4::NativeCommonDialogLayout::Kind::yes_no:pal4::NativeCommonDialogLayout::Kind::common);
    for(unsigned i=0;i<3;++i){if(!kind)box->Show(U"Feedback",3,[&](unsigned selection){order.push_back("selection:"+std::to_string(selection));},[&](auto file,auto repeat){Check(repeat==1,"prompt business sound repeat");order.push_back("business:"+std::string(file));});else box->ShowYesNo("Feedback",[&](auto file,auto repeat){Check(repeat==1,"YesNo business sound repeat");order.push_back("business:"+std::string(file));});order.clear();
        if(i==0)box->ActivateControl("BtNo");
        else{const auto key=i==1?VK_RETURN:VK_ESCAPE;(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,key,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,key,0);}
        box->RethrowEventError();Check(!box->Visible(),"prompt accepted selection closes before feedback");if(kind)order.push_back("observed-selection:"+std::to_string(box->LastSelection()));traces[kind*3+i]=order;order.clear();
    }}Check(cache.LiveCount()==0,"prompt cache borrowed owner retired");return traces;
}
std::array<Log,4> PopupTraces(pal4::NativeCeguiUiSession& ui,pal4::test::NativeFrameSession& frame,Log& order){
    std::array<Log,4> traces;pal4::NativeEventHandlerArray activity([](auto,auto){return 1u;},[](auto,auto,auto)->std::uint8_t{return 0u;});
    pal4::NativeMenuWindow menu(ui,activity,[&](auto name,auto,auto){order.push_back("command:"+std::string(name));});
    for(unsigned i=0;i<4;++i){menu.AddButton("chosen",1,2,"Choose",i!=3);menu.Show({300,100});order.clear();
        if(i==0||i==3){if(ui.HasUiPresentation()){const auto v=ui.UiPresentation()->PopupMenu();const auto r=v->Rectangle(0);v->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);v->PointerDown();v->PointerUp();}
            else{Check(frame.Begin()&&ui.Render(),"original popup feedback render");RwCameraEndUpdate(frame.camera);frame.updating=false;const auto module=GetModuleHandleW(L"CEGUIBase.dll");const auto button=menu.Button(0);const auto origin=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(button);const auto w=*reinterpret_cast<const float*>(button+268),h=*reinterpret_cast<const float*>(button+272);auto* system=reinterpret_cast<void*>(ui.SystemAddress());(void)pal4::detail::Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(system,origin.x+w/2,origin.y+h/2);(void)pal4::detail::Export<bool (__thiscall*)(void*,int)>(module,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);(void)pal4::detail::Export<bool (__thiscall*)(void*,int)>(module,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);}}
        else{const auto key=i==1?VK_RETURN:VK_ESCAPE;const unsigned scan=i==1?28:1;(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,key,scan<<16);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,key,(scan<<16)|(1u<<31));}
        menu.RethrowEventError();traces[i]=order;std::cerr<<(ui.HasUiPresentation()?"Modern":"Original")<<" popup "<<i<<":";for(const auto& item:order)std::cerr<<" "<<item;std::cerr<<std::endl;order.clear();if(menu.Visible())menu.HideAndCleanup();
    }menu.Close();return traces;
}
void SelectorFeedback(pal4::INativeUiPresentation& platform,Log& order){
    auto view=platform.CreateRoleSelector();view->SetVisible("BtnRole0",true);view->SetPresented(true);
    const auto r=view->Rectangle("BtnRole0");const auto click=[&]{view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();view->PointerUp();};
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::RoleSelectorPointerEvent::Kind::activate)order.emplace_back("role-choice");},{});
    view->BindPointerRelease([&](const auto&){order.emplace_back("release");});view->BindInput([&](const auto& e){order.emplace_back(e.kind==pal4::portable::RoleSelectorPointerEvent::Kind::activate?"role-choice":"move");},{});view->Activate("BtnRole0");Check(order==Log{"role-choice","feedback:wa01.wav","release"},"selector simulated activation has no added hover/move callback");order.clear();view->BindInput([&](const auto& e){if(e.kind==pal4::portable::RoleSelectorPointerEvent::Kind::activate)order.emplace_back("role-choice");},{});click();Check(order==Log{"role-choice","feedback:wa01.wav","release"},"selector source button feedback before raw release");order.clear();
    view->PointerDown();view->BindInput([&](const auto&){order.emplace_back("replacement");},{});view->PointerUp();Check(order.empty(),"selector replacement cancels old press and feedback");
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::RoleSelectorPointerEvent::Kind::activate){order.emplace_back("retire");view->SetPresented(false);view.reset();}},{});
    auto* raw=view.get();std::weak_ptr<pal4::portable::RoleSelectorView> observer=view;raw->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);raw->PointerDown();raw->PointerUp();Check(observer.expired()&&order==Log{"retire","feedback:wa01.wav"},"selector final owner safe feedback without stale release");order.clear();
}

template<class View> std::array<float,2> Hit(View& view,const std::string& name){
    const auto r=view.Rectangle(name);const std::array center{r[0]+r[2]/2,r[1]+r[3]/2};if(view.HitControl(center[0],center[1])==name)return center;
    for(float y=r[1]+1;y<r[1]+r[3];y+=2)for(float x=r[0]+1;x<r[0]+r[2];x+=2)if(view.HitControl(x,y)==name)return {x,y};
    throw std::runtime_error("source precise control has no hit: "+name);
}
template<class View> void Inventory(std::shared_ptr<View> view,const std::string& category,const std::string& list,Log& order){
    view->SetPresented(true);view->SetVisible(category,true);view->SetEnabled(category,true);const auto point=Hit(*view,category);
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::InventoryPointerEvent::Kind::category)order.emplace_back("category");else if(e.kind==pal4::portable::InventoryPointerEvent::Kind::activate)order.emplace_back("row");});
    view->BindPointerRelease([&](const auto&){order.emplace_back("release");});
    const auto click=[&](auto p){view->PointerMove(p[0],p[1]);view->PointerDown();view->PointerUp();};
    click(point);Check(order==Log{"category","feedback:wa01.wav","release"},"source category callback, default sound, raw release order");order.clear();
    view->SetEnabled(category,false);click(point);Check(order==Log{"feedback:wa05.wav"},"source disabled category denies without activation/release");order.clear();view->SetEnabled(category,true);
    view->SetRows(std::array{pal4::portable::InventoryRow{1,"row","1"},pal4::portable::InventoryRow{2,"row2","2"}});view->SetHover(0,false);view->Update(0);Check(order.empty(),"inventory programmatic selection is silent");
    const auto r=view->Rectangle(list);const auto state=view->Snapshot();const std::array row{r[0]+state.area[2]+8,r[1]+state.area[0]+8};
    click(row);Check(order==Log{"release","row","feedback:wa02.wav"},"source list raw release, click callback and selected feedback follow original System dispatch");order.clear();
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::InventoryPointerEvent::Kind::activate){order.emplace_back("row");view->SetRows({});}});click(row);Check(order==Log{"release","row"},"rebuilding row identities during callback suppresses obsolete list feedback");order.clear();
    unsigned old_calls{},new_calls{};view->BindInput([&](const auto& e){if(e.kind==pal4::portable::InventoryPointerEvent::Kind::category||e.kind==pal4::portable::InventoryPointerEvent::Kind::activate||e.kind==pal4::portable::InventoryPointerEvent::Kind::control_activate)++old_calls;});view->PointerMove(point[0],point[1]);view->PointerDown();view->BindInput([&](const auto& e){if(e.kind==pal4::portable::InventoryPointerEvent::Kind::category||e.kind==pal4::portable::InventoryPointerEvent::Kind::activate||e.kind==pal4::portable::InventoryPointerEvent::Kind::control_activate)++new_calls;});view->PointerUp();Check(!old_calls&&!new_calls&&order.empty(),"inventory handler replacement cancels old gesture and raw release");
    view->BindInput([&](const auto& e){if(e.kind==pal4::portable::InventoryPointerEvent::Kind::category){order.emplace_back("close");view->SetPresented(false);}});click(point);Check(order==Log{"close","feedback:wa01.wav"}&&!view->Snapshot().document_open,"inventory closing callback keeps one feedback and retires document");order.clear();
    view->SetPresented(true);view->SetPresented(false);Check(order.empty(),"inventory reopening is silent");
}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"new specialized feedback output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden specialized feedback host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"specialized feedback filesystem");
    Traces reference;std::array<Log,4> popup_reference;Log order;
    {pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"original prompt feedback session");pal4::NativeUiSoundPlayer sound(GetModuleHandleW(L"CEGUIBase.dll"),[&](auto file,auto repeat){Check(repeat==1,"default sound repeat");order.push_back("feedback:"+std::string(file));});
    Check(ui.LoadOriginalPuzzleFont(root)&&ui.InitializeWidgetRendering(root),"original prompt font/factories");for(const auto* name:{"OiramLook","biaoti_0","biaoti2_0","biaoti3_0","gy_0","duihuakuang_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+name+".imageset").c_str()),"explicit original prompt/Main skins");Check(ui.LoadOriginalMainLayout()&&ui.EnsureOriginalSystemBoldFont()&&ui.HideMainLayout(),"original prompt setup");
    reference=Prompts(ui,root,frame,order);popup_reference=PopupTraces(ui,frame,order);for(unsigned i=0;i<popup_reference.size();++i){std::cout<<"Original popup case "<<i<<':';for(const auto& e:popup_reference[i])std::cout<<' '<<e;std::cout<<'\n';}sound.RethrowCallbackError();sound.Close();ui.Stop();}
    for(unsigned i=0;i<reference.size();++i){std::cout<<"Original prompt case "<<i<<':';for(const auto& event:reference[i])std::cout<<' '<<event;std::cout<<'\n';Check(!reference[i].empty(),"original prompt trace not observed");}
    {pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.PrepareUiResourceAccess(root),"source specialized session");
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("specialized component does not use Main");},[&](auto member){return ui.ReadUiResource(member);}));auto* platform=ui.UiPresentation();platform->BindControlFeedback([&](pal4::SoundEvent event){order.push_back("feedback:"+std::string(pal4::DefaultUiSoundFile(event)));});
    Check(Prompts(ui,root,frame,order)==reference,"source prompt business/selection/default traces match actual original for activation, Enter and Escape");
    Check(PopupTraces(ui,frame,order)==popup_reference,"source popup actual original mouse/Enter/Escape/disabled feedback traces");try{SelectorFeedback(*platform,order);}catch(const std::exception& e){std::cerr<<"selector component: "<<e.what()<<std::endl;throw;}
    Inventory(platform->CreateProperty(),"PropCure","PropertyList",order);Inventory(platform->CreateEquipment(),"BtnEquipmentClass0","List",order);
    {auto role=platform->CreateRoleState();role->SetPresented(true);role->SetVisible("RolePanel1",true);role->SetEnabled("RolePanel1",true);const auto point=Hit(*role,"RolePanel1");unsigned calls{};role->BindInput([&](const auto& event){if(event.kind==pal4::portable::RoleStatePointerEvent::Kind::activate)++calls;});role->PointerMove(point[0],point[1]);role->PointerDown();role->PointerUp();Check(calls==1&&order.empty(),"source StaticImage role hotspot invokes business callback without invented button sound");
    role->BindInput([&](const auto& event){if(event.kind==pal4::portable::RoleStatePointerEvent::Kind::activate){++calls;role->SetPresented(false);role.reset();}});std::weak_ptr<pal4::portable::RoleStateView> observed=role;auto* dispatch=role.get();dispatch->PointerMove(point[0],point[1]);dispatch->PointerDown();dispatch->PointerUp();Check(calls==2&&observed.expired()&&order.empty(),"role last-owner retirement is safe and silent");}
    Check(!ui.ResourceLoads()&&!ui.TextureLoads()&&!ui.GlyphTextureCreates()&&!ui.RenderCalls(),"specialized source feedback has zero legacy asset/render use");platform->BindControlFeedback({});ui.Stop();}
    std::ofstream report(out/"receipt.json");report<<R"({"status":"passed","actual_original_prompt_order":true,"prompt_activate_enter_escape":true,"property_equipment_buttons_lists":true,"disabled_denial":true,"button_feedback_before_raw_release":true,"list_release_before_click":true,"row_rebuild_suppression":true,"replacement_cancellation":true,"close_reopen":true,"role_static_image_silent":true,"role_last_owner_retirement":true,"popup_original_feedback":true,"selector_default_feedback":true,"legacy_asset_loads":0,"actual_gameplay":false,"actual_audio":false,"all_ui_migrated":false})";
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"specialized feedback GAME_ROOT ASSETS NEW_OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("specialized feedback");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
