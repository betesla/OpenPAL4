#include "core/session/native_main_menu_navigation.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root){
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600) && !IsWindowVisible(frame.window),"Main navigation hidden SDK frame");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;
    Check(fs.ready,"Main navigation filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"Main navigation original UI");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") && ui.InitializeWidgetRendering(root),"Main navigation original widgets");
    Check(ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") && ui.LoadOriginalMainLayout(),"Main navigation actual layout");
    pal4::DialogManagerState globals;globals.SetWord(0x28u,1u);
    pal4::NativeMainMenuNavigation* current{};
    pal4::NativeEventHandlerArray active([&](auto member,auto slot){Check(current && current->OwnsActivity(member),"Main activity callback owner");return current->Callback(member,slot);},
        [&](auto member,auto slot,auto event){Check(current && current->OwnsActivity(member),"Main key callback owner");return current->Predicate(member,slot,event);});
    const auto key=[&](unsigned scan){std::array<unsigned,5> event{};event[4]=scan;
        return active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()));};
    for(unsigned cycle=0;cycle<2u;++cycle){
        pal4::NativeMainMenuNavigation navigation(ui,active,globals,0x123400u);current=&navigation;
        Check(ui.ShowMainLayout(),"Main owner shows the loaded root");
        Check(active.Size()==1u && navigation.SelectedIndex()==0u,"Main show registers one activity at first button");
        Check(key(208u) && navigation.SelectedIndex()==1u && *reinterpret_cast<const unsigned char*>(navigation.Button(1)+1201u),"Down selects/highlights actual LoadGame button");
        Check(!key(205u) && navigation.SelectedIndex()==1u,"Main vertical policy ignores Right");
        Check(key(28u) && ui.TakeMainMenuButtonClick()==1 && ui.TakeMainMenuButtonClick()==-1,"Enter emits exactly one actual DLL LoadGame click");
        Check(ui.HideMainLayout() && active.Size()==0u,"Main hide removes borrowed activity");
        Check(ui.ShowMainLayout() && active.Size()==1u && navigation.SelectedIndex()==1u,"Main re-entry preserves selection without duplicate activity");
        Check(key(200u) && navigation.SelectedIndex()==0u && key(208u) && key(28u) && ui.TakeMainMenuButtonClick()==1 && ui.TakeMainMenuButtonClick()==-1,"re-entry bindings do not duplicate clicks");
        for(unsigned step=0;step<4u;++step)Check(key(208u),"Down reaches About through the real main navigation");
        Check(navigation.SelectedIndex()==5u && key(28u) && ui.TakeMainMenuButtonClick()==5 && ui.TakeLoadPageClick()==-1,
            "About click remains a main-menu action and cannot become a LoadWindow page index");
        Check(frame.Begin() && ui.Render(),"Main navigation original DLL render");
        unsigned inline_calls{};
        ui.BindMainMenuCommandHandler([&](int button) {
            Check(button==5,"real About command reaches bound owner");
            using Capture=void* (__cdecl*)();
            const auto capture=reinterpret_cast<Capture>(GetProcAddress(
                GetModuleHandleA("CEGUIBase.dll"),"?getCaptureWindow@Window@CEGUI@@SAPAV12@XZ"));
            Check(capture && reinterpret_cast<std::uintptr_t>(capture())==navigation.Button(5),
                "command runs before DLL button capture is released");
            Check(ui.HideMainLayout() && active.Size()==0u,"command changes actual hierarchy inline");
            ++inline_calls;
        });
        Check(key(28u) && inline_calls==1u && ui.TakeMainMenuButtonClick()==-1,
            "bound command is synchronous and cannot be replayed by TakeAction");
        ui.RethrowMainMenuCommandError();
        ui.BindMainMenuCommandHandler({});
        Check(ui.ShowMainLayout(),"restore main for callback failure check");
        ui.BindMainMenuCommandHandler([](int){throw std::runtime_error("expected command error");});
        Check(key(28u),"DLL callback contains command exception");
        bool error_seen{};
        try{ui.RethrowMainMenuCommandError();}catch(const std::runtime_error& e){error_seen=std::string(e.what())=="expected command error";}
        Check(error_seen && ui.TakeMainMenuButtonClick()==-1,"command error preserved without a queued replay");
        ui.RethrowMainMenuCommandError();
        ui.BindMainMenuCommandHandler({});
        Check(ui.HideMainLayout() && active.Size()==0u,"Main owner teardown starts hidden");
    }
    current=nullptr;active.ReleaseStorage();
    std::cout<<"PASS: real Main controls, shared vertical input, highlight, Enter click, activity hide/re-entry and two-owner teardown\n";
}
}
int main(int argc,char** argv)try{Check(argc==2,"provide original root");pal4::test::NativeDesktopObservation desktop;Run(argv[1]);desktop.Check("Main menu navigation");return 0;}
catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
