#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/scene/native_world_map_window.h"
#include "ui/game/native_common_dialog_layout.h"
#include "core/session/native_game_timer_queue.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/game/control_page_view.h"
#include "native_smoke_pointer.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#include <rtfsyst.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out,int width,int height){
    using pal4::detail::Export;Check(!std::filesystem::exists(out),"new WorldMap evidence required");std::filesystem::create_directories(out);
    pal4::test::NativeExceptionTrace trace;
    pal4::test::NativeFrameSession frame;Check(frame.Start(width,height)&&!IsWindowVisible(frame.window),"hidden WorldMap frame");
    RECT bounds{0,0,width,height};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"WorldMap client size");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"WorldMap filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"WorldMap original resources");
    {
    pal4::NativeGameDatabase db;Check(db.Load(root),"WorldMap database");const auto dll=GetModuleHandleA("CEGUIBase.dll");
    const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
    pal4::NativeWorldMapWindow* current{};
    pal4::NativeEventHandlerArray activity([&](unsigned a,unsigned s){return current->Callback(a,s);},[&](unsigned a,unsigned s,unsigned e){return current->Predicate(a,s,e);});
    pal4::NativeGameTimerQueue timers([](auto,auto){throw std::logic_error("unexpected map timer kind");});Check(timers.Construct()!=0,"WorldMap timers");timers.SetWorldMapCallback([&](auto owner,auto,std::string_view name){Check(current&&owner==current->FrameAddress(),"WorldMap timer owner");current->AdvanceFlight(name);});
    const auto manager=activity.Address()-0x134u;
    std::unique_ptr<pal4::NativeCommonDialogLayout> prompt;
    unsigned script_owner{},next{},pushes{},releases{},inits{},captures{};std::map<unsigned,std::string> scripts;std::string pushed;
    pal4::NativeWorldMapServices services;services.current_arena=[] {return std::string("Q02");};services.set_default_cursor=[]{};services.script_owner=[&]{return reinterpret_cast<unsigned>(&script_owner);};
    services.create_interpreter=[&](auto,auto entry){scripts[++next]=entry;return next;};services.add_script_module=[](auto){return true;};services.function_name=[&](auto h)->std::string_view{return scripts.at(h);};services.full_path=services.function_name;
    services.execute_immediate=[&](auto h){Check(current&&scripts.at(h)=="init","WorldMap source initializer boundary");++inits;for(unsigned n=0;n<21;++n){std::array<unsigned,4> name{};name[1]=current->Word(0x98+n*16);(void)pal4::WorldMapButtons::SetVisibility(current->FrameAddress(),reinterpret_cast<unsigned>(name.data()),n==20?0:n==2?2:1,current->Buttons());}};
    services.push_prepared_module=[&](auto h){pushed=scripts.at(h);++pushes;};services.release_interpreter=[&](auto h){Check(scripts.erase(h)==1,"WorldMap release script metadata once");++releases;};services.cleanup_scripts=[]{};
    services.acquire_common_dialog=[&]() -> pal4::NativeCommonDialogLayout& {if(!prompt)prompt=std::make_unique<pal4::NativeCommonDialogLayout>(dll,ui,root);return *prompt;};services.play_sound=[](auto,auto){};
    const auto key=[&](unsigned vk){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,vk,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,vk,0);current->RethrowError();if(prompt)prompt->RethrowEventError();};
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"WorldMap actual render");const auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"WorldMap framebuffer");std::ofstream f(out/(std::string(name)+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"WorldMap capture");
        RECT client{};Check(GetClientRect(frame.window,&client)!=FALSE,"WorldMap capture client");
        std::ofstream(out/(std::string(name)+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<",\"client_width\":"<<client.right<<",\"client_height\":"<<client.bottom<<"}";++captures;};
    std::array<std::array<float,4>,22> geometry{};std::vector<std::array<unsigned,7>> flight;std::vector<std::array<float,2>> markers;unsigned sequence{};std::string sequence_name;
    const auto flight_state=[&]{std::array<unsigned,7> state{};for(unsigned n=0;n<7;++n)state[n]=current->Word(0x23c+n*4);return state;};
    {
        pal4::NativeWorldMapWindow page(ui,root,db,activity,timers,manager,services);current=&page;page.Show();
        for(unsigned n=0;n<22;++n){const auto w=page.Word(n==21?0x238:0x40+n*4);const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);geometry[n]={p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};}
        Check(page.Word(0x26c)==13,"WorldMap Q02 current location");
        (void)pal4::NativeCeguiWindowPointerEvents(dll).HandleMouseAtCenter(page.Word(0x44));page.RethrowError();Check(prompt&&prompt->Visible()&&page.Word(0x270)==1,"WorldMap original confirmation");key(VK_RETURN);Check(!prompt->Visible(),"WorldMap original confirmation closes");sequence=*reinterpret_cast<const unsigned*>(page.Word(0x238)+0x7d4);
        const auto oiram=GetModuleHandleA("OIRAMLOOK.dll");const auto sm=Export<void* (__cdecl*)()>(oiram,"?getSingletonPtr@OLSequenceImageManager@CEGUI@@SAPAV12@XZ")();
        for(const char* name:{"flya","flyb","flyc","flyd"}){pal4::detail::NativeString value(dll,name);const auto image=Export<void* (__thiscall*)(const void*,const void*)>(oiram,"?getOLSequenceImage@OLSequenceImageManager@CEGUI@@QBEPAVOLSequenceImage@2@ABVString@2@@Z")(sm,value.Data());if(reinterpret_cast<unsigned>(image)==sequence)sequence_name=name;}
        Check(!sequence_name.empty(),"original flight must select a named source sequence");
        while(page.Visible()&&flight.size()<2000){timers.Update(.017f);flight.push_back(flight_state());const auto position=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(page.Word(0x238));markers.push_back({position.x,position.y});}
        Check(!page.Visible()&&!flight.empty()&&flight.size()<2000&&pushes==1&&pushed=="Q05","WorldMap original timer arrival");page.Close();current=nullptr;prompt.reset();
    }
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("WorldMap leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
    const auto no_legacy=[&]{
        const auto wm=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        const auto absent=[&](const std::string& name){pal4::detail::NativeString value(dll,"WorldMap/"+name);Check(!Export<bool (__thiscall*)(const void*,const void*)>(dll,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,value.Data()),"ordinary WorldMap created a legacy control");};
        absent("Root");absent("ImgRole");for(unsigned n=1;n<=21;++n)absent("Btn"+std::to_string(n));
    };
    no_legacy();
    const auto pointer=[&](std::array<float,4> r,bool cancel=false){const auto point=pal4::rmlui::test::SmokeSourcePoint(frame.window,r[0]+r[2]*.5f,r[1]+r[3]*.5f);for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"WorldMap production pointer route");}current->RethrowError();};
    {
        pal4::NativeWorldMapWindow page(ui,root,db,activity,timers,manager,services);current=&page;page.Show();const auto view=page.Presentation();Check(view&&view==ui.UiPresentation()->WorldMap()&&view->Presented()&&!page.RootAddress(),"WorldMap production ordinary root without DLL object");
        no_legacy();Check(!Export<void* (__thiscall*)(const void*)>(dll,"?getModalTarget@System@CEGUI@@QBEPAVWindow@2@XZ")(reinterpret_cast<void*>(ui.SystemAddress())),"WorldMap no DLL modal target");
        draw("worldmap-open");
        for(unsigned n=0;n<22;++n){const auto name=n==21?std::string("ImgRole"):"Btn"+std::to_string(n+1);
            Check(view->IsVisible(name)==(n!=20),"WorldMap source visible locations/marker");
            std::array<unsigned,4> hidden_name{};
            if(n==20){
                // Display:none nodes have no current layout box after a DPI
                // change. Exercise the original reveal/hide operation before
                // measuring the source rectangle, preserving its initial state.
                hidden_name[1]=page.Word(0x98+n*16);
                (void)pal4::WorldMapButtons::SetVisibility(page.FrameAddress(),reinterpret_cast<unsigned>(hidden_name.data()),1,page.Buttons());view->Update(0);
            }
            const auto r=view->Rectangle(name);for(unsigned k=0;k<4;++k)if(std::abs(r[k]-geometry[n][k])>=.025f)
            throw std::runtime_error("WorldMap source geometry: "+name+" axis="+std::to_string(k)+" modern="+std::to_string(r[k])+" original="+std::to_string(geometry[n][k]));
            if(n==20){(void)pal4::WorldMapButtons::SetVisibility(page.FrameAddress(),reinterpret_cast<unsigned>(hidden_name.data()),0,page.Buttons());view->Update(0);Check(!view->IsVisible(name),"WorldMap source hidden location restored");}
        }
        key(VK_ESCAPE);Check(page.Visible(),"WorldMap original Esc does not close");
        pointer(view->Rectangle("Btn2"),true);Check(page.Word(0x270)==~0u&&(!prompt||!prompt->Visible()),"WorldMap cancelled click");
        Check(page.Word(0x3cu)==1u,"WorldMap cancelled pointer release retains source navigation order");key(VK_RETURN);Check(prompt&&prompt->Visible()&&page.Word(0x270)==1u,"WorldMap pointer release then keyboard confirms same source destination");key(VK_ESCAPE);
        pointer(view->Rectangle("Btn3"));Check(prompt&&prompt->Visible()&&page.Word(0x270)==~0u,"WorldMap locked destination warning");key(VK_RETURN);
        pointer(view->Rectangle("Btn2"));Check(prompt->Visible()&&page.Word(0x270)==1,"WorldMap actual modern confirmation");draw("worldmap-confirm");key(VK_ESCAPE);Check(!prompt->Visible()&&page.Word(0x270)==~0u,"WorldMap cancel confirmation resets pending target");
        pointer(view->Rectangle("Btn2"));key(VK_RETURN);Check(!prompt->Visible()&&view->Snapshot().controls.at("ImgRole").sequence==std::optional{sequence_name},"WorldMap direction matches original DLL sequence through ordinary source name");no_legacy();
        for(unsigned tick=0;tick<flight.size();++tick){timers.Update(.017f);Check(flight_state()==flight[tick],"WorldMap exact original flight values");if(tick+1<flight.size()){Check(page.Visible(),"WorldMap early arrival");const auto box=view->Rectangle("ImgRole");for(unsigned k=0;k<2;++k)Check(std::abs(box[k]-markers[tick][k])<.025f,"WorldMap original marker presentation at each timer step");if(tick==flight.size()/2)draw("worldmap-flight");}}
        Check(!page.Visible()&&!view->Snapshot().document_open&&pushes==2&&pushed=="Q05","WorldMap arrival transfers prepared destination and releases document");
        page.Show();draw("worldmap-reopened");page.Hide();Check(!view->Snapshot().document_open,"WorldMap hide releases document");page.Close();view->Key(28);current=nullptr;prompt.reset();
    }
    no_legacy();
    timers.Destroy();Check(scripts.empty()&&!timers.OutstandingAllocations(),"WorldMap metadata/timer retirement");
    std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"original WorldMap controllers with production RmlUi view\",\"source_controls\":22,\"flight_ticks\":"<<flight.size()<<",\"captures\":"<<captures<<",\"source_geometry\":true,\"source_visibility\":true,\"modal_without_legacy_target\":true,\"legacy_layout_absent\":true,\"pointer_release_navigation\":true,\"sequence_name_matches_original\":true,\"locked_destination\":true,\"confirmation_cancel\":true,\"pointer_cancel\":true,\"original_flight_bits\":true,\"direction_sequence\":true,\"prepared_destination\":\"Q05\",\"close_reopen_retirement\":true,\"actual_sdk_initializer\":false,\"actual_destination_loading\":false}";Check(bool(report),"WorldMap receipt");
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"WorldMap UI resource retirement");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4||argc==6,"usage: worldmap-view GAME_ROOT ASSETS OUTPUT [WIDTH HEIGHT]");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]),argc==6?std::stoi(argv[4]):800,argc==6?std::stoi(argv[5]):600);desktop.Check("WorldMap component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
