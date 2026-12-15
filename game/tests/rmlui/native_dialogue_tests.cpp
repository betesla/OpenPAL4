#include "ui/rmlui/host/win32_ui.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_talk_runtime.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/dialog.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output){
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden dialogue frame");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} filesystem;
    Check(filesystem.ready,"dialogue filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"dialogue native session");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") && ui.InitializeWidgetRendering(root) &&
          ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") && ui.LoadOriginalMainLayout(),"dialogue native startup resources");
    auto presentation=pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,
        (output/"rmlui.log").string(),[](int){throw std::logic_error("unexpected menu action in dialogue");},
        [&](std::string_view member){return ui.ReadUiResource(member);});
    auto* view=presentation.get();
    ui.SetUiPresentation(std::move(presentation));
    pal4::NativeEventHandlerArray active(
        [&](auto member,auto slot){return ui.DispatchScenarioActiveCallback(member,slot);},
        [&](auto member,auto slot,auto event){return ui.DispatchScenarioActivePredicate(member,slot,event);});
    ui.BindActiveHandlers(active);
    unsigned downs{},ups{},voices{},stops{};
    Check(ui.BindKeyboardHandlers([&](unsigned event){++downs;return active.Size() && active.DispatchKeyDown(active.GetLast(),event);},
        [&](unsigned event){++ups;return active.Size() && active.Contains(event);}),"dialogue native keyboard binding");
    ui.BindScenarioVoiceStop([&]{++stops;});
    pal4::NativeAngelScriptEngine engine;
    const char source[]=R"(void Main(){
        giSetPortrait("101G",true);
        giTalk("speaker\n<colour red=255 green=64 blue=0 alpha=255>AB</colour>","probe");
        global_mvar=1;
        giSetPortrait("101G",false);
        giTalk("A\nB\nC\nD\nE\nF\nG\nH\nI","");
        global_mvar=2;
    })";
    Check(engine.Raw()->AddScriptSection("native-dialogue","contract",source,sizeof(source)-1)>=0 &&
          engine.Raw()->Build("native-dialogue")>=0,"compile native dialogue SDK contract");
    pal4::NativeScriptFrameRunner runner(engine);runner.Queue("native-dialogue","Main");
    pal4::NativeScriptTalkRuntime talk(ui,runner.Context(),[]{return std::uint8_t{1};},[&](std::string_view path){
        Check(path.ends_with("probe.mp3"),"native voice path");++voices;return 100u;});
    pal4::NativeGameScriptServices services{};services.talk=&talk;services.portrait=&talk;
    pal4::NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);
    Check(runner.Tick(0,&talk)==pal4::NativeScriptFrameStatus::suspended && talk.Waiting() && engine.GlobalStoryVariable()==0,
          "actual native dialogue suspends SDK context");
    Check(voices==1 && talk.VoiceHandle()==100 && active.Size()==1,"voice/wait/activity have one native owner");
    const auto& dialog=ui.UiPresentation()->Dialogue();
    const auto draw=[&](const char* name){
        Check(frame.Begin() && ui.Render(),"draw native RmlUi dialogue");
        const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"dialogue readback");
        std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));
        Check(bool(file),"dialogue capture");return pixels;
    };
    const auto first=dialog.View();Check(first.configured&&first.typing&&!first.portrait.member.empty(),"dialogue rich layout and portrait prepared before Draw");
    draw("dialogue-before.rgba");draw("dialogue-before-repeat.rgba");
    Check(dialog.View().revision==first.revision && dialog.View().shown==first.shown,"Draw advanced native dialogue clock");
    Check(ui.AdvanceTime(.11f),"dialogue clock tick");const auto partial=dialog.View().shown;
    view->SetDialogueAttached(false);
    Check(ui.AdvanceTime(2)&&dialog.View().shown==partial && talk.Waiting(),"detached dialogue advanced or released wait");
    view->SetDialogueAttached(true);
    for(unsigned i=0;!dialog.View().typing->finished;++i){Check(i<512 && ui.AdvanceTime(.11f),"native typewriter stalled");}
    const auto left=draw("dialogue-left.rgba");
    Check(dialog.View().shown==dialog.View().characters && runner.Tick(0,&talk)==pal4::NativeScriptFrameStatus::suspended &&
          engine.GlobalStoryVariable()==0,"revealing dialogue resumed SDK script");
    unsigned red_pixels{};
    for(unsigned y=486;y<585;++y)for(unsigned x=206;x<700;++x){const auto at=(std::size_t(y)*800+x)*4;
        if(left[at]>180 && left[at+1]<120 && left[at+2]<100)++red_pixels;}
    Check(red_pixels>10,"native RmlUi rich-text glyph pixels missing");
    Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_RETURN,0) && ui.ScenarioDialogVisible(),"Enter down advanced native dialogue");
    Check(ui.ProcessMouseMessage(frame.window,WM_RBUTTONUP,0,0) && ui.ScenarioDialogVisible(),"right release advanced dialogue");
    RECT bounds{};Check(GetClientRect(frame.window,&bounds)!=FALSE,"dialogue pointer client bounds");
    Check(ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,MAKELPARAM(bounds.right/2,bounds.bottom/2)) &&
          !ui.ScenarioDialogVisible() && active.Size()==0 && talk.Waiting(),"left release did not close view before native wait polling");
    Check(runner.Tick(0,&talk)==pal4::NativeScriptFrameStatus::suspended && engine.GlobalStoryVariable()==1 && talk.Waiting(),
          "native script does not continue exactly into the next dialogue");
    const auto right=dialog.View();Check(!right.portrait_left && !right.portrait.member.empty(),"right portrait lost native state");
    const auto right_pixels=draw("dialogue-right.rgba");
    unsigned mirror_differences{};
    // The SDK test camera adds its RW logo below y=530; compare portrait rows
    // above that diagnostic overlay, rather than making the logo an oracle.
    for(unsigned y=static_cast<unsigned>(std::ceil(right.portrait_rect[1]));y<530;++y)
        for(unsigned x=0;x<199;++x)for(unsigned channel=0;channel<3;++channel)
            if(std::abs(int(left[(std::size_t(y)*800+x)*4+channel])-int(right_pixels[(std::size_t(y)*800+799-x)*4+channel]))>1)++mirror_differences;
    Check(mirror_differences==0,"native portrait mirror differs");
    unsigned confirms{};std::vector<std::uint32_t> boundaries{right.page_end};auto page=right.page;
    while(ui.ScenarioDialogVisible()){
        Check(++confirms<20 && ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_RETURN,0),"native pagination key release");
        const auto current=dialog.View();
        if(current.visible && current.page!=page){page=current.page;boundaries.push_back(current.page_end);}
        Check(engine.GlobalStoryVariable()==1,"page confirmation advanced native script before wait polling");
    }
    Check(boundaries==std::vector<std::uint32_t>({8,16,17}) && confirms==6,"native original pagination boundaries changed");
    Check(runner.Tick(0,&talk)==pal4::NativeScriptFrameStatus::finished && engine.GlobalStoryVariable()==2 && !talk.Waiting() &&
          active.Size()==0 && voices==1 && stops==2,"native final wait/voice/activity release");
    {
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    pal4::detail::NativeString name(module,"ScenarioDialog/Root");
    Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,
        "?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()),"RmlUi dialogue created a CEGUI ScenarioDialog root");
    } // Destroy the borrowed DLL string before ui.Stop unloads its module.
    std::ofstream report(output/"dialogue-model.json");dialog.WriteReport(report);report.close();
    engine.SetCallbacks(nullptr);ui.ClearKeyboardHandlers();ui.UnbindActiveHandlers();active.ReleaseStorage();ui.Stop();
    std::ofstream receipt(output/"receipt.json");
    receipt<<"{\"status\":\"passed\",\"backend\":\"rmlui-d3d9\",\"native_sdk_wait\":true,\"native_voice_owner\":true,\"cegui_dialogue_created\":false,"
        "\"rich_text_pixels\":"<<red_pixels<<",\"mirror_differences\":"<<mirror_differences<<",\"confirms\":"<<confirms
        <<",\"native_key_downs\":"<<downs<<",\"native_key_ups\":"<<ups<<",\"all_ui_migrated\":false}";
}
}
int main(int argc,char** argv)try{
    Check(argc==4,"usage: native-dialogue-tests GAME_ROOT CONVERTED_UI OUTPUT");
    pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native RmlUi dialogue");
    std::cout<<"PASS native RmlUi dialogue, SDK waits, rich text, portraits, paging and cleanup\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
