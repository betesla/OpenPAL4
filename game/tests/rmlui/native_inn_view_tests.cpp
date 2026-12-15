#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ui/game/native_inn_selector_window.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/game/control_page_view.h"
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
constexpr unsigned Offsets[]{0x58,0x5c,0x60,0x64,0x68};
constexpr const char* Names[]{"BtnSettle","BtnDelegate","BtnExit","imgBottom","PanelButton"};
struct State{std::array<std::array<float,4>,5> rectangles{};bool delegate{};};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;Check(!std::filesystem::exists(out),"new Inn evidence required");std::filesystem::create_directories(out);
    pal4::test::NativeExceptionTrace trace;
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Inn frame");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"Inn client size");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"Inn filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Inn original resources");
    {
    pal4::NativeGameDatabase db;Check(db.Load(root),"Inn original database");const auto dll=GetModuleHandleA("CEGUIBase.dll");
    const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
    pal4::NativeInnSelectorWindow* current{};
    pal4::NativeEventHandlerArray activity([&](unsigned a,unsigned s){return current->Callback(a,s);},[&](unsigned a,unsigned s,unsigned e){return current->Predicate(a,s,e);});
    const auto manager=activity.Address()-0x134u;
    const auto key=[&](unsigned value){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,value,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,value,0);current->RethrowError();};
    std::vector<State> reference;std::vector<int> key_results;
    {
        pal4::NativeInnSelectorWindow page(ui,root,db,activity,manager);current=&page;
        for(unsigned expanded:{0u,1u,0u,1u}){
            page.Show(expanded);State state;state.delegate=visible(reinterpret_cast<void*>(page.Window(0x5c)),false);
            for(unsigned n=0;n<5;++n){const auto w=page.Window(Offsets[n]);const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);state.rectangles[n]={p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};}
            reference.push_back(state);key(VK_DOWN);key(VK_RETURN);Check(!page.Visible(),"original Inn navigation closes");key_results.push_back(page.Result());
            page.Show(expanded);key(VK_ESCAPE);Check(!page.Visible()&&!page.Result(),"original Inn Escape result");
        }page.Close();current=nullptr;
    }
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("Inn input leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
    const auto no_legacy=[&]{
        const auto manager=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        for(const char* suffix:{"Root","BtnSettle","BtnDelegate","BtnExit","PanelButton","imgBottom"}){
            pal4::detail::NativeString name(dll,"SettleSelectWindow/"+std::string(suffix));
            Check(!Export<bool (__thiscall*)(const void*,const void*)>(dll,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()),"ordinary Inn must not create any legacy layout/control");
        }
    };
    no_legacy();
    unsigned captures{},clicks{},cases{};
    const auto draw=[&](const std::string& name){Check(frame.Begin()&&ui.Render(),"Inn formal rendering");const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Inn actual framebuffer");std::ofstream f(out/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"Inn capture");++captures;return pixels;};
    const auto pointer=[&](std::array<float,4> r,bool cancel=false){const auto position=MAKELPARAM(int(r[0]+r[2]*.5f),int(r[1]+r[3]*.5f));
        for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,position),"Inn formal pointer route");}current->RethrowError();};
    {
        pal4::NativeInnSelectorWindow page(ui,root,db,activity,manager);current=&page;auto view=page.Presentation();Check(view&&view==ui.UiPresentation()->InnSelector(),"Inn uses production neutral factory");
        for(unsigned cycle=0;cycle<reference.size();++cycle){
            page.Show(cycle%2);no_legacy();Check(page.Visible()&&view->Presented()&&!page.RootAddress(),"Inn modern root absent and presented");
            Check(!Export<void* (__thiscall*)(const void*)>(dll,"?getModalTarget@System@CEGUI@@QBEPAVWindow@2@XZ")(reinterpret_cast<void*>(ui.SystemAddress())),"Inn modern input must not borrow DLL modal target");
            Check(view->IsVisible("BtnDelegate")==reference[cycle].delegate,"Inn expanded visibility");
            for(unsigned n=0;n<5;++n){const auto r=view->Rectangle(Names[n]);for(unsigned j=0;j<4;++j)Check(std::abs(r[j]-reference[cycle].rectangles[n][j])<.025f,"Inn original controller geometry");}
            constexpr unsigned titles[]{278,189,30};for(unsigned n=0;n<3;++n){const auto text=db.FindTableTextById("GameString",titles[n]);Check(text&&view->Snapshot().controls.at(Names[n]).text==pal4::ConvertGameTextToUtf8(*text),"Inn source title");}
            if(cycle<2)draw("inn-mode-"+std::to_string(cycle));
            key(VK_DOWN);key(VK_RETURN);Check(!page.Visible()&&page.Result()==key_results[cycle]&&!view->Snapshot().document_open,"Inn original navigation result and closed document");
            page.Show(cycle%2);key(VK_ESCAPE);Check(!page.Visible()&&!page.Result()&&!view->Snapshot().document_open,"Inn modal Escape result and release");++cases;
        }
        for(unsigned expanded:{0u,1u})for(unsigned n:{0u,1u,2u}){if(!expanded&&n==1)continue;page.Show(expanded);const auto r=view->Rectangle(Names[n]);pointer(r,true);Check(page.Visible()&&!page.Result(),"Inn cancelled pointer preserves result");pointer(r);Check(!page.Visible()&&page.Result()==int(n==0?1:n==1?2:0)&&!view->Snapshot().document_open,"Inn synchronous original action and close");++clicks;}
        page.Show(1);pointer(view->Rectangle("BtnExit"),true);
        Check(page.Visible()&&*reinterpret_cast<const unsigned*>(page.FrameAddress()+0x3cu)==2u,"Inn raw release tracks original index after cancelled pointer");
        key(VK_UP);key(VK_RETURN);Check(!page.Visible()&&page.Result()==2,"Inn cancelled pointer then keyboard preserves source navigation");
        no_legacy();
        page.Show(1);draw("inn-reopened");page.Close();Check(!page.Visible()&&!view->Snapshot().document_open,"Inn explicit retirement closes document");view->Key(28);Check(!page.Visible(),"retired Inn key callback inactive");current=nullptr;
    }
    no_legacy();
    Check(!activity.Size(),"Inn modal navigation does not insert activity");
    std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"original Inn TimerFrame controllers with production RmlUi factory\",\"source_layout_cases\":"<<cases<<",\"actual_pointer_actions\":"<<clicks<<",\"captures\":"<<captures<<",\"source_geometry\":true,\"source_titles\":true,\"original_keyboard_navigation\":true,\"modal_without_legacy_target\":true,\"legacy_layout_absent\":true,\"pointer_release_navigation\":true,\"cancel_preserves_selection\":true,\"three_original_results\":true,\"close_reopen_retirement\":true,\"game_script_integration\":false,\"actual_room_service\":false}";Check(bool(report),"Inn receipt");
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Inn UI resource retirement");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: inn-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Inn component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
