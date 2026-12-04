#include "ui/game/native_introduction_window.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "core/scripting/native_event_handler_array.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root){
    using pal4::detail::Export;
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600) && !IsWindowVisible(frame.window),"Introduction hidden SDK frame");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Introduction filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"Introduction UI");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") && ui.InitializeWidgetRendering(root),"Introduction widgets");
    Check(ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") && ui.LoadOriginalMainLayout() && ui.HideMainLayout(),"Introduction original font/layout");
    pal4::NativeGameDatabase db;Check(db.Load(root),"Introduction actual database");
    const auto module=GetModuleHandleA("CEGUIBase.dll");pal4::NativeIntroductionWindow* current{};
    constexpr unsigned outside=0x123456u;unsigned outside_resumes{};
    pal4::NativeEventHandlerArray active([&](auto member,auto slot){if(member==outside){if(slot==16u)++outside_resumes;return 1u;}Check(current && current->OwnsActivity(member),"Introduction activity owner");return current->Callback(member,slot);},
        [&](auto member,auto slot,auto event)->std::uint8_t{if(member==outside)return 0u;Check(current && current->OwnsActivity(member),"Introduction input owner");return current->Predicate(member,slot,event);});
    (void)active.Insert(outside);
    const auto text=[&](unsigned w){const auto string=Export<const void* (__thiscall*)(const void*)>(module,"?getText@Window@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(w));return std::string(Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(string));};
    const auto key=[&](unsigned scan){std::array<unsigned,5> event{};event[4]=scan;const auto result=active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()));current->RethrowEventError();return result;};
    const auto click=[&](unsigned w){(void)pal4::NativeCeguiWindowPointerEvents(module).HandleMouseAtCenter(w);current->RethrowEventError();};
    const auto& table=db.Tables().at("Introduction");
    const auto field=[&](const char* name){auto f=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& x){return x.name==name;});Check(f!=table.fields.end(),"Introduction field exists");return static_cast<std::size_t>(f-table.fields.begin());};
    const auto id_field=field("ID"),name_field=field("NAME"),body_field=field("INTRODUCTION");
    unsigned closes{},checked{};
    for(unsigned cycle=0;cycle<2u;++cycle){
      {
        pal4::NativeIntroductionWindow page(ui,root,db,active,0x123400u,[&]{++closes;current->SetVisible(false);});current=&page;
        page.SetVisible(true);Check(active.GetLast()==page.FrameAddress()+0xb0u,"Introduction first group enters panel input");
        const auto user_data=[&](unsigned w){return reinterpret_cast<std::uintptr_t>(Export<void* (__thiscall*)(const void*)>(module,
            "?getUserData@Window@CEGUI@@QBEPAXXZ")(reinterpret_cast<void*>(w)));};
        for(unsigned group=0;group<4u;++group)Check(user_data(page.FrameWord(0x88u+group*4u))==group,
            "original Introduction group index is stored in Window UserData");
        Check(user_data(page.FrameWord(0x98u))==1u,"original Introduction subitem ID is stored in Window UserData");
        Check(key(1u) && active.GetLast()==page.FrameAddress()+0x28u,"Panel Escape resumes main group navigation");
        Check(key(205u) && page.FrameWord(0x3cu)==1u && key(28u),"main horizontal Right and Enter open Story group");
        constexpr std::array<std::array<unsigned,5>,4> ids{{{{1,2,0,0,0}},{{8,9,10,11,0}},{{3,4,5,6,7}},{{12,13,14,15,16}}}};
        for(unsigned group=0;group<4u;++group){
            click(page.FrameWord(0x88u+group*4u));
            for(unsigned sub=0;sub<5u && ids[group][sub];++sub){
                click(page.FrameWord(0x98u+sub*4u));const auto id=ids[group][sub];
                const auto row=std::find_if(table.rows.begin(),table.rows.end(),[&](const auto& x){return std::get<unsigned>(x[id_field])==id;});Check(row!=table.rows.end(),"Introduction record exists");
                Check(text(page.FrameWord(0x98u+sub*4u))==*pal4::ConvertGameTextToUtf8(std::get<std::string>((*row)[name_field])) &&
                    text(page.FrameWord(0x80u))==*pal4::ConvertGameTextToUtf8(std::get<std::string>((*row)[body_field])),"actual DLL sub label and complete formatted body match original GameDB");
                Check(key(208u) && key(200u),"actual information scrollbar consumes Down/Up");
                Check(frame.Begin() && ui.Render(),"Introduction original DLL text renders");++checked;
            }
        }
        Check(key(1u) && key(1u) && active.Size()==1u,"panel then main Escape close actual Introduction input");
        page.SetVisible(true);click(page.FrameWord(0x84u));Check(active.Size()==1u,"actual Close button removes both activity members");
      }
      Check(outside_resumes==2u*(cycle+1u),"destroying a hidden Introduction does not resume an unrelated page again");
    }
    current=nullptr;(void)active.Remove(outside);active.ReleaseStorage();Check(checked==32u && closes==4u,"two owners verify all sixteen descriptions and close paths");
    std::cout<<"PASS: Introduction original DLL all16 records twice, main/sub selection, scroll, Escape/Close, render and two-owner cleanup\n";
}
}
int main(int argc,char** argv)try{Check(argc==2,"provide original root");pal4::test::NativeDesktopObservation desktop;Run(argv[1]);desktop.Check("Introduction window");return 0;}
catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
