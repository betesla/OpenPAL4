#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cmath>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& output){
    using pal4::detail::Export;using pal4::detail::NativeString;
    Check(!std::filesystem::exists(output),"use a new control-page evidence directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden control page host");
    struct Files{bool ready=RtFSManagerOpen(8)!=FALSE;~Files(){if(ready)RtFSManagerClose();}} files;Check(files.ready,"control page filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"control page original resources");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"control page original widgets");
    for(const auto* set:{"kuang_0","kuang2_0","zi_0","gy_0","jingquedianji_0","maimai_0","duihuakuang_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+set+".imageset").c_str()),"control page original imageset");
    const auto base=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto original=[&]{
        NativeString source(base,"gamedata\\ui\\layouts\\magicWindow.xml"),prefix(base,"controlOracle/"),empty(base,"");
        return Export<void* (__thiscall*)(void*,const void*,const void*,const void*,void*,void*)>(base,"?loadWindowLayout@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@00P6A_NPAV32@AAV42@2PAX@Z3@Z")(manager,source.Data(),prefix.Data(),empty.Data(),nullptr,nullptr);
    }();
    Check(original&&ui.BindDialogRootParent(reinterpret_cast<unsigned>(original),true),"control page original oracle root");
    const auto window=[&](std::string name){NativeString key(base,"controlOracle/"+name);return Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());};
    unsigned samples{},activations{};std::string activated;
    {
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
        auto view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"magicWindow");
        view->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate){++activations;activated=e.control;}});
        // Match the controller's mutually exclusive panels before testing actions.
        Export<void (__thiscall*)(void*,bool)>(base,"?setVisible@Window@CEGUI@@QAEX_N@Z")(window("PanelStunt"),false);
        view->SetVisible("PanelStunt",false);
        view->SetText("BtnMagicPoint0","Action");view->SetText("EditInfo","Original rich <dc1>detail</dc1>.");view->SetPresented(true);
        const auto draw=[&](const char* name){Check(frame.Begin(),"control page frame");host.Draw([&]{view->Draw(0);});const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"control page framebuffer");std::ofstream f(output/name,std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"control page capture");return pixels;};
        const auto baseline=draw("normal.rgba");
        constexpr const char* categories[]{"BtnStunt","BtnMagicWater","BtnMagicFire","BtnMagicThunder","BtnMagicAir","BtnMagicEarth"};
        const auto system=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@System@CEGUI@@SAPAV12@XZ")();
        (void)Export<bool (__thiscall*)(void*,float,float)>(base,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(system,799,599);
        const auto target=Export<void* (__thiscall*)(const void*,const pal4::CeguiPoint*)>(base,"?getTargetWindow@System@CEGUI@@ABEPAVWindow@2@ABVVector2@2@@Z");
        std::array<void*,6> buttons{};for(unsigned i=0;i<6;++i)buttons[i]=window(categories[i]);
        for(unsigned i=0;i<6;++i){const auto r=view->Rectangle(categories[i]);const auto p=pal4::NativeCeguiWindowPointerEvents(base).AbsolutePosition(reinterpret_cast<unsigned>(buttons[i]));Check(std::abs(r[0]-p.x)<.02f&&std::abs(r[1]-p.y)<.02f,"source category position");
            // All source five alpha controls plus the rectangular Earth button;
            // sample overlap and transparent edges against DLL global targeting.
            for(int y=-1;y<=65;y+=3)for(int x=-1;x<=65;x+=3){const pal4::CeguiPoint point{p.x+x+.25f,p.y+y+.25f};const auto old=target(system,&point);std::string expected;for(unsigned j=0;j<6;++j)if(old==buttons[j])expected=categories[j];const auto hit=view->HitControl(point.x,point.y);const std::string actual=hit=="BtnStunt"||hit=="BtnMagicWater"||hit=="BtnMagicFire"||hit=="BtnMagicThunder"||hit=="BtnMagicAir"||hit=="BtnMagicEarth"?hit:"";if(expected!=actual)throw std::runtime_error("control page source target mismatch at "+std::to_string(point.x)+","+std::to_string(point.y)+": "+expected+"/"+actual);++samples;}
        }
        for(unsigned i=0;i<7;++i){const auto name="BtnStunt"+std::to_string(i);const auto w=window(name);const auto r=view->RelativeSize(name);Check(std::abs(r[0]-Export<float (__thiscall*)(const void*)>(base,"?getWidth@Window@CEGUI@@QBEMXZ")(w))<.00001f&&std::abs(r[1]-Export<float (__thiscall*)(const void*)>(base,"?getHeight@Window@CEGUI@@QBEMXZ")(w))<.00001f,"source relative Stunt size");}
        const auto r=view->Rectangle("BtnMagicPoint0");view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!activations,"cancelled scalar activation");view->PointerDown();view->PointerUp();Check(activations==1&&activated=="BtnMagicPoint0","synchronous scalar activation");
        view->SetEnabled("BtnMagicPoint0",false);Check(!view->IsEnabled("BtnMagicPoint0"),"scalar disable state");view->PointerDown();view->PointerUp();if(activations!=1)throw std::runtime_error("disabled scalar activation: "+activated+" enabled="+std::to_string(view->IsEnabled("BtnMagicPoint0")));view->SetEnabled("BtnMagicPoint0",true);
        view->SetText("EditInfo","Changed rich details");Check(draw("changed.rgba")!=baseline,"rich details must change actual pixels");view->SetText("EditInfo","Original rich <dc1>detail</dc1>.");view->PointerMove(799,599);view->PointerCancel();Check(draw("restored.rgba")==baseline,"scalar/rich presentation must restore pixels");
        view->SetPresented(false);Check(!view->Snapshot().document_open,"hidden control page document retained");view->SetPresented(true);Check(draw("reopened.rgba")==baseline,"reopened scalar page pixels");view->SetPresented(false);view->BindInput({});view.reset();
    }
    Export<void (__thiscall*)(void*,void*)>(base,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,original);
    ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"control page normal UI stop");
    std::ofstream report(output/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"source Magic control presentation component\",\"original_dll_target_samples\":"<<samples<<",\"source_stunt_relative_geometry\":true,\"synchronous_activation\":true,\"disabled_and_cancel\":true,\"rich_pixels_restore\":true,\"reopen_pixels_restore\":true,\"normal_ui_stop\":true,\"actual_game_actions\":false,\"original_visual_parity\":false}";Check(bool(report),"control page receipt");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: control-page-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Magic control-page component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
