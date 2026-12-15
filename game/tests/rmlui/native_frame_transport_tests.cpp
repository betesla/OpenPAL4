#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/draw_overlay_view.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <d3d9.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <limits>
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
// Test-only observation of the DLL desktop's updateSelf dispatch. The actual
// export injectTimePulse calls Window::update, which calls vtable+0xe8 before
// visiting children. The original slot is forwarded; no DLL code is patched.
// Install only for synchronous AdvanceTime; restore before other window calls.
class DesktopTimeObservation {
    void* desktop_;
    void** original_;
    std::array<void*,59> table_{};
    inline static DesktopTimeObservation* active_{};
    static void __fastcall Update(void* desktop,void*,float elapsed){
        auto& self=*active_;Check(desktop==self.desktop_,"time observer desktop");
        ++self.calls;
        reinterpret_cast<void (__thiscall*)(void*,float)>(self.original_[58])(desktop,elapsed);
    }
public:
    unsigned calls{};
    explicit DesktopTimeObservation(void* desktop):desktop_(desktop),original_(*reinterpret_cast<void***>(desktop)){
        Check(!active_,"one time observer");std::copy_n(original_,table_.size(),table_.begin());
        table_[58]=reinterpret_cast<void*>(&Update);active_=this;*reinterpret_cast<void***>(desktop_)=table_.data();
    }
    ~DesktopTimeObservation(){*reinterpret_cast<void***>(desktop_)=original_;active_=nullptr;}
};
class FixtureGpuState {
    IDirect3DStateBlock9* saved_{};
public:
    explicit FixtureGpuState(IDirect3DDevice9* device){
        Check(SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL,&saved_))&&saved_,"fixture GPU state block");
        Check(SUCCEEDED(saved_->Capture()),"fixture GPU state capture");
    }
    void Restore(){Check(SUCCEEDED(saved_->Apply()),"fixture GPU state restore");saved_->Release();saved_=nullptr;}
    ~FixtureGpuState(){if(saved_){saved_->Apply();saved_->Release();}}
};
struct MouseSentinel {
    unsigned& calls;
    explicit MouseSentinel(unsigned& calls):calls(calls){}
    virtual bool OnEvent(const void*)const{++calls;return false;}
    virtual ~MouseSentinel()=default;
};
struct Connections {
    HMODULE module;std::vector<void*> owned;
    ~Connections(){for(auto* connection:owned){reinterpret_cast<void (__thiscall*)(void*)>((*reinterpret_cast<void***>(connection))[2])(connection);pal4::detail::Export<void (__thiscall*)(void*)>(module,"?release@Referenced@CEGUI@@QBEXXZ")(connection);}}
};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"use a new frame transport evidence directory");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden frame transport host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"frame transport filesystem");
    pal4::NativeCeguiUiSession ui;
    if(!ui.Start(root,800,600)||!ui.LoadOriginalPuzzleFont(root)||!ui.InitializeWidgetRendering(root)||!ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")||!ui.LoadOriginalMainLayout()||!ui.HideMainLayout())throw std::runtime_error(ui.LastError());
    const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    auto* sheet=pal4::detail::Export<void* (__thiscall*)(const void*)>(module,"?getGUISheet@System@CEGUI@@QBEPAVWindow@2@XZ")(reinterpret_cast<void*>(ui.SystemAddress()));
    {DesktopTimeObservation time(sheet);Check(ui.AdvanceTime(.125f)&&time.calls==1,"legacy time reaches actual DLL desktop");}
    const auto legacy_root=ui.MainRootAddress();Check(legacy_root!=0&&ui.ShowMainLayout()&&frame.Begin(),"legacy reference GUI");
    const auto legacy_before=ui.RenderCalls();Check(ui.Render()&&ui.RenderCalls()==legacy_before+1,"legacy GUI invokes original renderer");
    const auto legacy=frame.ReadPixels();Check(!legacy.empty(),"legacy frame readback");Check(ui.HideMainLayout(),"hide legacy root before replacement");
    unsigned mouse_calls{};
    {
        Connections connections{module};
        const auto subscribe=reinterpret_cast<void* (__thiscall*)(void*,void**,const void*,void*)>((*reinterpret_cast<void***>(sheet))[2]);
        for(const char* name:{"?EventMouseMove@Window@CEGUI@@2VString@2@B","?EventMouseButtonDown@Window@CEGUI@@2VString@2@B","?EventMouseButtonUp@Window@CEGUI@@2VString@2@B","?EventMouseWheel@Window@CEGUI@@2VString@2@B"}){
            void* connection{};subscribe(sheet,&connection,GetProcAddress(module,name),new MouseSentinel(mouse_calls));Check(connection!=nullptr,"DLL mouse sentinel connected");connections.owned.push_back(connection);
        }
        // Establish the sentinel using the public DLL API without OS capture.
        (void)pal4::detail::Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(reinterpret_cast<void*>(ui.SystemAddress()),20,20);
        Check(mouse_calls>0,"independent DLL mouse sentinel alive");mouse_calls=0;
        unsigned commands{};
        ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](int){++commands;},[&](auto member){return ui.ReadUiResource(member);}));
        Check(ui.QueuedOverlayCount()==0,"replacement retires cached old GUI quads");
        {DesktopTimeObservation time(sheet);
            Check(ui.AdvanceTime(0)&&ui.AdvanceTime(.125f)&&ui.AdvanceTime(.5f)&&time.calls==0,"modern clock does not update DLL windows");
            Check(!ui.AdvanceTime(-1)&&!ui.AdvanceTime(std::numeric_limits<float>::quiet_NaN())&&time.calls==0,"invalid time remains rejected");
        }
        const auto capture=GetCapture();
        for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP,WM_RBUTTONDOWN,WM_RBUTTONUP,WM_MBUTTONDOWN,WM_MBUTTONUP,WM_MOUSEWHEEL})
            Check(!ui.ProcessMouseMessage(frame.window,message,message==WM_MOUSEWHEEL?120u<<16:0u,(20u<<16)|20u),"unhandled modern world input passes through");
        Check(!mouse_calls&&GetCapture()==capture,"modern world mouse does not inject DLL or capture OS pointer");
        // A deliberately visible reference root must not draw behind a modern page.
        pal4::detail::Export<void (__thiscall*)(void*,bool)>(module,"?setVisible@Window@CEGUI@@QAEX_N@Z")(reinterpret_cast<void*>(legacy_root),true);
        const auto blank=[&](bool render){Check(frame.Begin({17,31,47,255}),"blank frame begin");if(render)Check(ui.Render(),"empty selected GUI pass");return frame.ReadPixels();};
        const auto original_renders=ui.RenderCalls();const auto blank_pixels=blank(false);
        Check(blank(true)==blank_pixels&&ui.RenderCalls()==original_renders,"modern blank frame ignores visible DLL root");
        ui.UiPresentation()->SetVisible(true);
        auto* device=static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        const std::array states{std::pair{D3DRS_CULLMODE,DWORD(D3DCULL_CW)},std::pair{D3DRS_ALPHABLENDENABLE,DWORD(FALSE)},std::pair{D3DRS_SRCBLEND,DWORD(D3DBLEND_DESTALPHA)},std::pair{D3DRS_COLORWRITEENABLE,DWORD(1)},std::pair{D3DRS_ZWRITEENABLE,DWORD(TRUE)},std::pair{D3DRS_FOGENABLE,DWORD(TRUE)}};
        const auto draw=[&](bool through_session){
            Check(frame.Begin({17,31,47,255}),"modern GUI frame begin");
            FixtureGpuState fixture_state(device);
            for(const auto [state,value]:states)Check(SUCCEEDED(device->SetRenderState(state,value)),"seed game GPU state");
            Check(SUCCEEDED(device->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE)),"seed game vertex format");
            const auto gui_before=ui.GuiRenderCalls();
            if(through_session)Check(ui.Render()&&ui.GuiRenderCalls()==gui_before+1,"selected GUI counted once");else ui.UiPresentation()->Render();
            Check(ui.RenderCalls()==original_renders,"modern GUI does not invoke DLL renderer");
            for(const auto [state,value]:states){DWORD actual{};Check(SUCCEEDED(device->GetRenderState(state,&actual))&&actual==value,"modern GUI restores game GPU state");}
            DWORD fvf{};Check(SUCCEEDED(device->GetFVF(&fvf))&&fvf==(D3DFVF_XYZ|D3DFVF_DIFFUSE),"modern GUI restores vertex format");
            fixture_state.Restore(); // Return to RenderWare before its EndUpdate/ShowRaster.
            return frame.ReadPixels();
        };
        (void)draw(true);const auto direct=draw(false),selected=draw(true);
        Check(direct==selected&&selected!=blank_pixels,"session framebuffer equals direct selected backend RGBA");
        std::ofstream image(out/"menu.rgba",std::ios::binary);image.write(reinterpret_cast<const char*>(selected.data()),selected.size());Check(bool(image),"write modern framebuffer");
        // A source overlay batch draws independently of the GUI pass and never
        // needs the old renderer as a GPU-state initializer.
        ui.UiPresentation()->SetVisible(false);ui.ClearQueuedOverlays();
        const auto overlay=ui.UiPresentation()->DrawOverlay();overlay->Text("system","UI frame 123",{30,30,280,80},{0,0,800,600},1,1);
        Check(overlay->Pending()==1&&frame.Begin({17,31,47,255}),"ordinary overlay queued");
        Check(ui.RenderQueuedOverlays()&&ui.RenderCalls()==original_renders,"ordinary overlay bypasses legacy empty renderer");
        const auto overlay_pixels=frame.ReadPixels();Check(overlay_pixels!=blank_pixels,"ordinary overlay actual pixels");
        ui.ClearQueuedOverlays();Check(ui.QueuedOverlayCount()==0,"ordinary overlay clear");
        Check(frame.Begin({17,31,47,255})&&ui.RenderQueuedOverlays(),"empty modern overlay flush");
        const auto empty_pixels=frame.ReadPixels();
        if(empty_pixels!=blank_pixels||ui.RenderCalls()!=original_renders){
            unsigned changed{};for(std::size_t i=0;i<std::min(empty_pixels.size(),blank_pixels.size());++i)if(empty_pixels[i]!=blank_pixels[i]){if(!changed)std::cerr<<"empty flush first byte="<<i<<" actual="<<unsigned(empty_pixels[i])<<" expected="<<unsigned(blank_pixels[i])<<'\n';++changed;}
            std::cerr<<"empty flush changed bytes="<<changed<<" legacy renders="<<ui.RenderCalls()<<" expected="<<original_renders<<'\n';
            for(const auto& [name,pixels]:{std::pair{"blank.rgba",&blank_pixels},std::pair{"empty.rgba",&empty_pixels}}){std::ofstream raw(out/name,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels->data()),pixels->size());}
        }
        Check(empty_pixels==blank_pixels&&ui.RenderCalls()==original_renders,"empty modern flush draws no stale GUI or overlay");
        Check(commands==0&&mouse_calls==0,"frame tests do not create game actions or DLL mouse input");
    }
    ui.Stop();
    std::ofstream report(out/"receipt.json");report<<R"({"status":"passed","hidden_window":true,"legacy_time_observed":true,"modern_time_dll_updates":0,"modern_mouse_dll_events":0,"world_mouse_messages":8,"world_mouse_pass_through":true,"os_capture_unchanged":true,"cached_gui_retired":true,"legacy_reference_root_ignored":true,"direct_backend_rgba_equal":true,"gpu_render_states":6,"gpu_vertex_format_restored":true,"ordinary_overlay_pixels":true,"empty_overlay_draws_nothing":true,"modern_legacy_renderer_calls":0,"actual_gameplay":false,"all_ui_migrated":false})";
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"frame-transport GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("frame transport component");return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
