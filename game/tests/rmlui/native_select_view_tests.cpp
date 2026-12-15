#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ui/game/native_select_dialog_layout.h"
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
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;Check(!std::filesystem::exists(out),"new Select evidence required");std::filesystem::create_directories(out);
    pal4::test::NativeExceptionTrace trace;
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Select frame");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"Select client size");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"Select filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Select original resources");
    {
    const auto dll=GetModuleHandleA("CEGUIBase.dll");
    const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
    pal4::NativeSelectDialogLayout* current{};
    pal4::NativeEventHandlerArray activity([&](unsigned a,unsigned s){return current->Callback(a,s);},[&](unsigned a,unsigned s,unsigned e){return current->Predicate(a,s,e);});
    const auto manager=activity.Address()-0x134u;
    const auto key=[&](unsigned value){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,value,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,value,0);current->RethrowEventError();};
    const auto populate=[&](unsigned count){for(unsigned i=0;i<count;++i)current->AddItem("Option "+std::to_string(i));current->SetDefaultSelection(-7);current->Show("Choose an option");};
    const auto legacy_box=[&](unsigned w){const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);return std::array<float,4>{p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};};
    constexpr unsigned counts[]{0,1,2,5,2,0};
    std::vector<std::array<std::array<float,4>,3>> reference;
    std::vector<std::vector<std::array<float,4>>> row_reference;
    {
        pal4::NativeSelectDialogLayout page(ui,root,activity,manager);current=&page;
        for(unsigned count:counts){populate(count);reference.push_back({legacy_box(page.Window(132)),legacy_box(page.Window(136)),legacy_box(page.Window(144))});std::vector<std::array<float,4>> rows;for(unsigned i=0;i<count;++i){const auto list=*reinterpret_cast<const unsigned*>(page.FrameAddress()+104);const auto panel=*reinterpret_cast<const unsigned*>(list+i*4);const auto children=*reinterpret_cast<const unsigned*>(panel+32);rows.push_back(legacy_box(*reinterpret_cast<const unsigned*>(children)));}row_reference.push_back(std::move(rows));key(VK_ESCAPE);Check(!page.Visible()&&page.LastSelection()==-7,"original Select Esc uses script default");}
        page.Close();current=nullptr;
    }
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("Select input leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
    const auto no_legacy=[&]{
        const auto wm=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        const auto absent=[&](const std::string& name){pal4::detail::NativeString value(dll,name);Check(!Export<bool (__thiscall*)(const void*,const void*)>(dll,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,value.Data()),"ordinary Select created a legacy control");};
        for(const char* name:{"di","EditQuestion","Panelhead","Panelbody","Panelfoot","StaticAnswer"})absent("SelectDialog/"+std::string(name));
        if(current&&current->Presentation())for(const auto& [name,state]:current->Presentation()->Snapshot().controls)if(name.starts_with("SelectDialogBtn_")||name.starts_with("SelectDialogPanel_"))absent(name);
    };
    no_legacy();
    unsigned captures{},clicks{},cases{};
    const auto draw=[&](const std::string& name){Check(frame.Begin()&&ui.Render(),"Select formal rendering");const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Select framebuffer");std::ofstream f(out/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"Select capture");++captures;};
    const auto pointer=[&](std::array<float,4> r,bool cancel=false){const auto point=MAKELPARAM(int(r[0]+r[2]*.5f),int(r[1]+r[3]*.5f));for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"Select formal pointer route");}current->RethrowEventError();};
    {
        pal4::NativeSelectDialogLayout page(ui,root,activity,manager);current=&page;auto view=page.Presentation();Check(view&&view==ui.UiPresentation()->SelectDialog(),"Select production factory");
        // Q06/QN03 func2102 creates two copied answer controls before showing
        // its admission-trial question. Exercise that exact dynamic path.
        page.AddItem("1.Yes");page.AddItem("2.No");page.SetDefaultSelection(1);page.Show("Ready for the admission trial?");
        Check(page.Visible()&&view->Presented(),"two-option admission dialog opens");key(VK_ESCAPE);Check(!page.Visible(),"admission dialog closes");
        for(unsigned cycle=0;cycle<std::size(counts);++cycle){populate(counts[cycle]);no_legacy();Check(page.Visible()&&view->Presented()&&!page.RootAddress(),"Select root absent and modern presented");
            Check(!Export<void* (__thiscall*)(const void*)>(dll,"?getModalTarget@System@CEGUI@@QBEPAVWindow@2@XZ")(reinterpret_cast<void*>(ui.SystemAddress())),"Select does not borrow legacy modal target");
            const char* names[]{"EditQuestion","Panelhead","Panelfoot"};for(unsigned n=0;n<3;++n){const auto box=view->Rectangle(names[n]);for(unsigned j=0;j<4;++j)if(std::abs(box[j]-reference[cycle][n][j])>=.025f)throw std::runtime_error("Select source geometry mismatch cycle"+std::to_string(cycle)+" control"+names[n]+" field"+std::to_string(j)+" actual"+std::to_string(box[j])+" expected"+std::to_string(reference[cycle][n][j]));}
            for(unsigned row=0;row<counts[cycle];++row){std::string answer;for(const auto& [name,state]:view->Snapshot().controls)if(state.text&&*state.text=="Option "+std::to_string(row)&&view->IsVisible(name,true)){Check(answer.empty(),"ambiguous visible Select answer");answer=name;}Check(!answer.empty(),"missing visible Select answer");const auto box=view->Rectangle(answer);for(unsigned j=0;j<4;++j)Check(std::abs(box[j]-row_reference[cycle][row][j])<.025f,"Select dynamic answer source geometry");}
            if(cycle==3)draw("select-five-options");key(VK_ESCAPE);Check(!page.Visible()&&page.LastSelection()==-7&&!view->Snapshot().document_open,"Select Esc result and document release");++cases;
        }
        populate(3);key(VK_DOWN);key(VK_DOWN);key(VK_RETURN);Check(!page.Visible()&&page.LastSelection()==2,"Select original navigation and Enter");
        populate(4);std::string answer;for(const auto& [name,state]:view->Snapshot().controls)if(state.text&&*state.text=="Option 3"&&view->IsVisible(name,true))answer=name;Check(!answer.empty(),"Select dynamic fourth row");const auto r=view->Rectangle(answer);pointer(r,true);Check(page.Visible()&&page.LastSelection()==-1,"Select cancelled pointer preserves result");pointer(r);Check(!page.Visible()&&page.LastSelection()==3&&!view->Snapshot().document_open,"Select synchronous pointer choice");++clicks;
        populate(4);answer.clear();for(const auto& [name,state]:view->Snapshot().controls)if(state.text&&*state.text=="Option 3"&&view->IsVisible(name,true))answer=name;
        Check(!answer.empty(),"Select pooled fourth row must be resolved from current contents");pointer(view->Rectangle(answer),true);
        Check(page.Visible()&&*reinterpret_cast<const unsigned*>(page.FrameAddress()+60u)==3u,"Select raw release after cancelled press tracks original row");
        key(VK_UP);key(VK_RETURN);Check(!page.Visible()&&page.LastSelection()==2,"Select pointer release then keyboard selects previous source row");no_legacy();
        populate(1);draw("select-reopened");page.Close();Check(!page.Visible()&&!view->Snapshot().document_open,"Select retirement");view->Key(28);current=nullptr;
    }
    no_legacy();
    std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"original dynamic SelectDialog with production RmlUi factory\",\"source_layout_cases\":"<<cases<<",\"actual_pointer_actions\":"<<clicks<<",\"captures\":"<<captures<<",\"script_default_escape\":true,\"original_keyboard_navigation\":true,\"modal_without_legacy_target\":true,\"legacy_layout_absent\":true,\"legacy_dynamic_controls_absent\":true,\"pointer_release_navigation\":true,\"dynamic_rows_reused\":true,\"cancel_preserves_selection\":true,\"close_reopen_retirement\":true,\"game_script_integration\":false}";Check(bool(report),"Select receipt");
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Select UI resource retirement");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: select-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Select component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
