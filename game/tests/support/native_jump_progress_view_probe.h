#pragma once
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_frame_update.h"
#include "ui/game/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
namespace pal4::test {
inline void VerifyNativeJumpProgressView(NativeCeguiUiSession& ui,const std::filesystem::path& root,
    NativeUiFrameUpdate& frames,const std::function<std::uint64_t()>& render){
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    using detail::Export;using detail::NativeString;
    check(ui.UiPresentation()&&ui.LoadOriginalMinimapLayout(root)&&ui.LoadOriginalSceneHudLayout(),"jump source resources");
    auto* manager=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    NativeString path(module,"gamedata\\ui\\layouts\\JumpHintWindow.xml"),prefix(module,"JumpOracle/"),empty(module,"");
    auto* oracle=Export<void* (__thiscall*)(void*,const void*,const void*,const void*,void*,void*)>(module,"?loadWindowLayout@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@00P6A_NPAV32@AAV42@2PAX@Z3@Z")(manager,path.Data(),prefix.Data(),empty.Data(),nullptr,nullptr);
    check(oracle,"jump oracle source layout");
    struct Retire{HMODULE module;void* manager;void* root;~Retire(){Export<void (__thiscall*)(void*,void*)>(module,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,root);}} retire{module,manager,oracle};
    NativeString name(module,"JumpOracle/ImgProgess");
    auto* image=Export<void* (__thiscall*)(void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data());check(image,"jump oracle mask");
    auto* system=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@System@CEGUI@@SAPAV12@XZ")();
    struct Parents final:IDialogLayoutParentRuntime {
        HMODULE module;std::uint32_t desktop;
        Parents(HMODULE m,void* d):module(m),desktop(reinterpret_cast<std::uint32_t>(d)){}
        std::uint32_t ReadWord(std::uint32_t a)override{std::uint32_t v;std::memcpy(&v,reinterpret_cast<const void*>(a),4);return v;}
        void BuildUtf8Buffer(std::uint32_t a)override{(void)Export<void* (__thiscall*)(const void*)>(module,"?build_utf8_buff@String@CEGUI@@ABEPAEXZ")(reinterpret_cast<void*>(a));}
        std::uint32_t DesktopWindow()override{return desktop;}
        bool IsChild(std::uint32_t p,std::uint32_t c)override{return Export<bool (__thiscall*)(const void*,const void*)>(module,"?isChild@Window@CEGUI@@QBE_NPBV12@@Z")(reinterpret_cast<void*>(p),reinterpret_cast<void*>(c));}
        void RemoveChild(std::uint32_t p,std::uint32_t c)override{Export<void (__thiscall*)(void*,void*)>(module,"?removeChildWindow@Window@CEGUI@@QAEXPAV12@@Z")(reinterpret_cast<void*>(p),reinterpret_cast<void*>(c));}
        void AddChild(std::uint32_t p,std::uint32_t c)override{Export<void (__thiscall*)(void*,void*)>(module,"?addChildWindow@Window@CEGUI@@QAEXPAV12@@Z")(reinterpret_cast<void*>(p),reinterpret_cast<void*>(c));}
    } parents(module,Export<void* (__thiscall*)(const void*)>(module,"?getGUISheet@System@CEGUI@@QBEPAVWindow@2@XZ")(system));
    NativeJumpHintProgressState legacy{};BindNativeJumpHintProgress(module,legacy,reinterpret_cast<unsigned>(oracle),reinterpret_cast<unsigned>(image),parents);
    check(ui.LoadOriginalJumpHintProgressLayout(),"modern jump source view");
    const auto view=ui.UiPresentation()->JumpHintProgress();const auto& state=ui.JumpHintProgressState();
    check(view&&state[9]==0u&&state[10]==1u&&!view->Snapshot().document_open,"modern jump has no DLL root and starts closed");
    for(unsigned i:{11u,12u})check(state[i]==legacy[i],"jump baseline source relative geometry differs");
    const auto get_x=Export<float (__thiscall*)(const void*)>(module,"?getXPosition@Window@CEGUI@@QBEMXZ"),get_width=Export<float (__thiscall*)(const void*)>(module,"?getWidth@Window@CEGUI@@QBEMXZ");
    unsigned checks{};
    SetNativeJumpHintProgressVisible(module,legacy,true,parents);check(ui.SetJumpHintProgressVisible(true),"show modern jump");
    for(const float delta:{0.f,.5f,.25f,1.75f,.01f,3.f}){
        AdvanceNativeJumpHintProgress(module,legacy,delta,parents);check(ui.AdvanceJumpHintProgress(delta),"advance modern jump");view->Update(0);
        check(state[13]==legacy[13],"shared jump progress differs");
        check(std::fabs(view->RelativeSize("ImgProgess")[0]-get_width(image))<.00001f&&std::fabs(view->RelativePosition("ImgProgess")[0]-get_x(image))<.00001f,"jump source mask geometry differs");checks+=3;
    }
    SetNativeJumpHintProgressVisible(module,legacy,false,parents);
    check(ui.SetJumpHintProgressVisible(false)&&!view->Snapshot().document_open,"hide closes jump document");
    const auto before=state[13];check(ui.AdvanceJumpHintProgress(1.f)&&state[13]==before&&!view->Snapshot().document_open,"hidden jump neither ticks nor reopens");
    check(ui.LoadOriginalJumpHintProgressLayout()&&ui.SetJumpHintProgressVisible(true)&&state[13]==0u,"jump reopen uses cached baseline and resets progress");
    (void)frames.Update(.5);check(std::fabs(std::bit_cast<float>(state[13])-.2f)<.00001f,"actual UI frame advances visible jump once");
    const bool menu=ui.UiPresentation()->Visible();ui.UiPresentation()->SetVisible(false);
    struct Restore{NativeCeguiUiSession& ui;bool menu;~Restore(){(void)ui.SetJumpHintProgressVisible(false);ui.UiPresentation()->SetVisible(menu);}} restore{ui,menu};
    check(render()>10000u,"modern jump actually changes GPU framebuffer");
    check(ui.SetJumpHintProgressVisible(false),"hide modern jump after render");(void)frames.Update(.1);
    check(std::fabs(std::bit_cast<float>(state[13])-.2f)<.00001f&&!view->Snapshot().document_open,"actual frame skips hidden jump");
    std::cout<<"Native jump progress view: source_geometry="<<checks<<" no_DLL_layout=1 shared_algorithm=1 frame_once=1 hidden_no_reopen=1 reopen_reset=1 gpu_pixels=1 actual_jump=0\n";
}
}
