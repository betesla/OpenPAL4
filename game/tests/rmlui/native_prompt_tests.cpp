#include "ui/rmlui/host/win32_ui.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_common_dialog_cache.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_common_dialog_runtime.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/base/preview_text_codec.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output,bool legacy){
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden prompt frame");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE) && SetWindowPos(frame.window,nullptr,0,0,
        bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"prompt pointer client");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"prompt filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600) && ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") &&
        ui.InitializeWidgetRendering(root) && ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") && ui.LoadOriginalMainLayout() &&
        ui.EnsureOriginalSystemBoldFont(),"prompt original resources");
    if(!legacy)ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,
        (output/"rmlui.log").string(),[](int){throw std::logic_error("modal prompt leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
    Check(ui.HideMainLayout(),"hide prompt background menu");
    const auto module=GetModuleHandleA("CEGUIBase.dll");pal4::NativeCommonDialogCache cache(module,ui,root);
    std::ofstream report(output/"geometry.json");report<<"{\"backend\":\""<<(legacy?"cegui":"rmlui")<<"\",\"cases\":[";unsigned cases{};
    const auto key=[&](unsigned value){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,value,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,value,0);};
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"prompt native render");const auto pixels=frame.ReadPixels();
        std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));Check(bool(file),"prompt capture");return pixels;};
    unsigned sounds{};auto sound=[&](std::string_view file,unsigned repeat){Check((file=="wa03.wav"||file=="wa04.wav")&&repeat==1,"prompt original audio request");++sounds;};
    {
        auto box=cache.Acquire();Check(cache.Acquire()==box && cache.LiveCount()==1,"shared full prompt identity");
        const std::u32string texts[]{U"Prompt",U"这是原布局中的确认问题。请选择是或否。",U"First line\nSecond line\nThird line",U"A long prompt to wrap across several lines without guessing the original window size or introducing a screenshot layout.",
            U"",std::u32string(15,U'确'),std::u32string(16,U'确'),std::u32string(17,U'确'),std::u32string(18,U'确'),std::u32string(35,U'确')};
        for(unsigned text=0;text<std::size(texts);++text)for(unsigned flags=0;flags<8;++flags){
            box->Show(texts[text],static_cast<std::uint8_t>(flags),{},sound);Check(box->Visible()&&box->LastSelection()==2,"common initial selection");
            if(cases++)report<<',';report<<"{\"text\":"<<text<<",\"flags\":"<<flags<<",\"boxes\":[";bool first=true;
            for(const char* name:{"Root","FrameMessage","FrameButton","Message","BtOk","BtYes","BtNo"}){if(!first)report<<',';first=false;const auto g=box->Geometry(name);
                report<<'['<<g[0]<<','<<g[1]<<','<<g[2]<<','<<g[3]<<']';}report<<"]}";report.flush();
            if(text==3 && flags==3)draw("common-long.rgba");box->Close();
        }
        if(!legacy){
            box->Show(U"确定要<colour red=255 green=187 blue=0 alpha=255>读取这个进度</colour>吗？",3,{},sound);
            const auto pixels=draw("common-colour.rgba");const auto r=box->Geometry("Root"),m=box->Geometry("Message");unsigned colored{};
            for(int y=int(r[1]+m[1]);y<int(r[1]+m[1]+m[3]);++y)for(int x=int(r[0]+m[0]);x<int(r[0]+m[0]+m[2]);++x){
                const auto i=(y*800+x)*4;if(pixels[i]>150 && pixels[i+1]>80 && pixels[i+2]<60)++colored;
            }
            Check(colored>10,"original prompt colour markup was not rendered as yellow glyphs");box->Close();
        }
        unsigned calls{};for(unsigned flags=1;flags<8;++flags){
            box->Show(U"Choose",static_cast<std::uint8_t>(flags),[&](unsigned result){Check(!box->Visible() && result==((flags&2)?2u:4u),"Escape selection and close ordering");++calls;},sound);
            key(VK_ESCAPE);Check(!box->Visible(),"common Escape close");
        }Check(calls==7,"Escape callback exactly once per prompt");
        box->Show(U"Reentrant",3,[&](unsigned value){Check(value==1&&!box->Visible(),"reentrant prompt close before callback");
            box->Show(U"Replacement",4,[&](unsigned result){Check(result==4,"replacement OK result");++calls;},sound);},sound);
        const auto generation=box->SelectionGeneration();key(VK_RETURN);
        Check(box->Visible()&&box->SelectionGeneration()>generation,"callback replacement lost its new prompt");key(VK_RETURN);Check(!box->Visible()&&calls==8,"replacement was activated more than once");
        box->Show(U"Mouse",3,[&](unsigned result){Check(result==2,"mouse No result");++calls;},sound);
        const auto g=box->Geometry("BtNo"),r=box->Geometry("Root");const auto position=MAKELPARAM(int(r[0]+g[0]+g[2]/2),int(r[1]+g[1]+g[3]/2));
        Check(ui.ProcessMouseMessage(frame.window,WM_MOUSEMOVE,0,position)&&ui.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,0,position)&&
              ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,position)&&!box->Visible()&&calls==9,"actual pointer common No");
        box->Show(U"Cancelled",3,[&](unsigned){throw std::logic_error("cancelled callback invoked");},sound);
        box->ReleaseSelectionCallback();box->ActivateControl("BtNo");Check(!box->Visible()&&box->LastSelection()==2,"retired callback still invoked");
        pal4::NativeAngelScriptEngine engine;
        constexpr char source[]="void Choose(){global_mvar=-1;giShowCommonDialogInSelectMode(\"SDK confirmation\",0.5f,0.4f);global_mvar=giCommonDialogGetLastSelect();}";
        Check(engine.Raw()->AddScriptSection("prompt","contract",source,sizeof(source)-1)>=0 && engine.Raw()->Build("prompt")>=0,"compile prompt SDK script");
        pal4::NativeScriptFrameRunner runner(engine);
        pal4::NativeScriptCommonDialogRuntime wait(runner.Context(),{1,[&]{box->ReleaseSelectionCallback();return box->FrameAddress();},
            [&](auto owner,std::string_view text,auto,auto,auto flags,auto){Check(owner==box->FrameAddress(),"SDK prompt owner");box->Show(pal4::PreviewTextCodec::DecodeUtf8(text),std::uint8_t(flags),{},sound);},
            [&](auto owner){Check(owner==box->FrameAddress(),"SDK prompt visible owner");return box->Visible();},
            [&](auto owner){Check(owner==box->FrameAddress(),"SDK prompt selection owner");return static_cast<int>(box->LastSelection());}});
        pal4::NativeGameScriptServices services{};services.dialogs=&wait;services.common_selection=&wait;
        pal4::NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);runner.Queue("prompt","Choose");
        const auto status=runner.Tick(0,&wait);if(status==pal4::NativeScriptFrameStatus::failed)throw std::runtime_error(runner.Error());
        Check(status==pal4::NativeScriptFrameStatus::suspended&&wait.BlocksScript()&&box->Visible()&&engine.GlobalStoryVariable()==-1,"actual SDK common wait");
        draw("common-sdk.rgba");Check(runner.Tick(0,&wait)==pal4::NativeScriptFrameStatus::suspended,"drawing continued common SDK wait");
        key(VK_RIGHT);key(VK_RETURN);Check(!box->Visible()&&wait.BlocksScript()&&engine.GlobalStoryVariable()==-1,"prompt input resumed SDK directly");
        Check(runner.Tick(0,&wait)==pal4::NativeScriptFrameStatus::finished&&!wait.BlocksScript()&&engine.GlobalStoryVariable()==0,"No did not continue same SDK context with original selection predicate");
        engine.SetCallbacks(nullptr);
        auto yesno=cache.Acquire(pal4::NativeCommonDialogLayout::Kind::yes_no);Check(cache.LiveCount()==2,"separate CommonDialog2 owner");
        for(const bool yes:{false,true}){yesno->ShowYesNo("Yes or No",sound);Check(yesno->Visible()&&yesno->LastSelection()==0,"YesNo initial selection");
            if(yes)key(VK_RETURN);else key(VK_ESCAPE);Check(!yesno->Visible()&&yesno->LastSelection()==unsigned(yes),"YesNo original results");}
        yesno->ShowYesNo("Fixed original layout",sound);draw("yes-no.rgba");yesno->Close();
        {
            const auto look=GetModuleHandleA("OIRAMLOOK.dll");alignas(16) unsigned char processor[64]{};
            pal4::detail::Export<void (__thiscall*)(void*)>(look,"??0XmlBreakLabelProcessor@RichText@CEGUI@@QAE@XZ")(processor);
            const auto accepts=pal4::detail::Export<bool (__thiscall*)(void*,const char*)>(look,"?labelCanHandle@XmlBreakLabelProcessor@RichText@CEGUI@@UAE_NPBD@Z");
            Check(accepts(processor,"br")&&!accepts(processor,"BR")&&!accepts(processor,"br/")&&!accepts(processor,"break"),"original XML break processor tag grammar");
            // The exported constructor initializes only the vtable and borrowed
            // parser pointer; this processor owns no resources. Its first
            // virtual slot is labelCanHandle, not a deleting destructor.
            std::ofstream proof(output/"break-label-grammar.json");proof<<"{\"status\":\"passed\",\"original_br_label\":true,\"case_sensitive\":true,\"slash_belongs_to_xml_syntax\":true}";Check(bool(proof),"break label grammar receipt");
        }
        if(!legacy){
            Check(!box->RootAddress()&&!yesno->RootAddress()&&box->Identity()&&yesno->Identity(),"RmlUi exposes a fake DLL root");
            const auto manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
            for(const char* name:{"CommonDialog/Root","CommonDialog2/Root"}){pal4::detail::NativeString value(module,name);
                Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,value.Data()),"RmlUi created CEGUI prompt layout");}
        }
    }
    Check(!cache.LiveCount(),"cached prompt consumers leaked");ui.Stop();report<<"],\"status\":\"passed\",\"case_count\":"<<cases<<",\"sdk_wait\":true,\"copied_callback_reentry\":true,\"sounds\":"<<sounds<<",\"all_ui_migrated\":false}";report.close();Check(bool(report),"prompt receipt");
}
}
int main(int argc,char** argv)try{Check(argc==5,"usage: native-prompt-tests GAME_ROOT UI OUTPUT rmlui|legacy");pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],argv[2],std::filesystem::absolute(argv[3]),std::string_view(argv[4])=="legacy");desktop.Check("native prompts");std::cout<<"PASS native CommonDialog/CommonDialog2, copied callbacks, actual SDK and cleanup\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
