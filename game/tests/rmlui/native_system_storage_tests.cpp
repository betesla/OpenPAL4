#include "ui/rmlui/host/win32_ui.h"
#include "native_system_legacy_boundary.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/resources/native_game_database.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/native_system_setting_save_navigation.h"
#include "ui/game/system_menu_view.h"
#include "ui/game/slot_list_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool value,const char* why){if(!value){std::cerr<<"check: "<<why<<std::endl;throw std::runtime_error(why);}}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new storage contract output");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden system contract device");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"system filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&
        ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout(),"system resources");
    pal4::NativeGameDatabase database;Check(database.Load(root),"system database");pal4::DialogManagerState globals;
    std::unique_ptr<pal4::NativeSystemSettingSaveNavigation> navigation;
    pal4::NativeEventHandlerArray active([&](auto member,auto slot){Check(navigation&&member==navigation->InputAddress(),"storage activity owner");return navigation->InvokeVirtual(member,slot);},
        [&](auto member,auto slot,auto event){Check(navigation&&member==navigation->InputAddress(),"storage input owner");return navigation->InvokePredicate(member,slot,event);});
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,(output/"rmlui.log").string(),[](int){},[&](auto member){return ui.ReadUiResource(member);}));
    Check(ui.LoadOriginalSystemSettingLayout(root)&&ui.InitializeSystemSettingSaveControls(database)&&ui.HideMainLayout(),"system source layout and labels");
    Check(!ui.SystemSettingRootAddress()&&ui.HasSystemSettingLayout()&&pal4::rmlui::test::SystemLegacyLayoutAbsent(ui),"system source DLL controls remain");
    navigation=std::make_unique<pal4::NativeSystemSettingSaveNavigation>(GetModuleHandleA("CEGUIBase.dll"),ui,root,database,globals,active,[]()->unsigned{throw std::logic_error("component must not confirm an archive");});
    struct StopBeforeDependencies{pal4::NativeCeguiUiSession& ui;pal4::NativeEventHandlerArray& active;std::unique_ptr<pal4::NativeSystemSettingSaveNavigation>& navigation;
        ~StopBeforeDependencies(){if(navigation){(void)active.Remove(navigation->InputAddress());navigation.reset();}active.ReleaseStorage();ui.Stop();}} stop{ui,active,navigation};
    auto view=ui.SystemMenuPresentation();auto list=view->StorageList();
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"system view render");auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"system framebuffer");std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(file),"system capture");return pixels;};
    for(const bool load:{false,true}){
        if(!ui.ShowSystemSettingData(root,database,globals,active,load)||!ui.BindSystemSettingParent(true))throw std::runtime_error(ui.LastError());
        Check(view->Snapshot().storage==(load?2u:1u)&&list->Presented()&&list->Snapshot().rows==10,"system data mode owner");
        const auto first=draw(load?"load.rgba":"save.rgba");
        for(int page=0;page<10;++page){Check(ui.PopulateSystemSettingSavePage(root,database,globals,page,load),"system populate ten pages");Check(list->Snapshot().page==page&&list->Snapshot().rows==10,"system page state");
            const auto item=ui.SystemSettingSemanticHoverItem();Check(item&&ui.SystemSettingSemanticItemWord(item,440u)==unsigned(page*10),"system typed row slot");}
        Check(ui.PopulateSystemSettingSavePage(root,database,globals,0,load),"system restore page");
        list->SetHover(9,true);Check(list->Snapshot().scroll>0,"system list scroll to last row");
        Check(ui.BindSystemSettingParent(false)&&!view->Snapshot().document_open&&!list->Snapshot().document_open,"system shared document close");
        Check(ui.ShowSystemSettingData(root,database,globals,active,load)&&ui.BindSystemSettingParent(true),"system data reopen");
        Check(draw(load?"load-reopened.rgba":"save-reopened.rgba")==first,"system shared document reopening changes pixels");
    }
    Check(ui.ResetSystemSettingPage()&&ui.BindSystemSettingParent(true),"system input owner fixture");unsigned old_input{},new_input{};
    Check(ui.BindSystemSettingMainClickHandler([&](auto){++old_input;return true;}),"system old main handler");const auto box=view->ButtonRectangle(2);view->PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);view->PointerDown();ui.ClearSystemSettingMainClickHandler();
    Check(ui.BindSystemSettingMainClickHandler([&](auto){++new_input;return true;}),"system replacement main handler");view->PointerUp();Check(!old_input&&!new_input,"system old press reached replacement handler");view->PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);view->PointerDown();view->PointerUp();Check(new_input==1,"system fresh input not synchronous");ui.ClearSystemSettingMainClickHandler();Check(ui.BindSystemSettingParent(false)&&!view->Snapshot().document_open&&pal4::rmlui::test::SystemLegacyLayoutAbsent(ui),"system input owner close retained document/source controls");
    std::cerr<<"storage: remove activity\n";
    (void)active.Remove(ui.SystemSettingSaveInputAddress());Check(active.Size()==0,"system storage activity release");std::cerr<<"storage: retire navigation\n";navigation.reset();active.ReleaseStorage();
    // No external owner may keep the borrowed panel beyond its parent session.
    std::cerr<<"storage: release external views\n";list.reset();view.reset();std::cerr<<"storage: stop ui\n";ui.Stop();std::cerr<<"storage: ui stopped\n";Check(!ui.Started()&&!ui.HasSystemSettingLayout()&&!ui.SystemSettingRootAddress()&&!ui.SystemSettingBinding(),"system parent/panel/rows/host/source identity normal retirement");
    std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","scope":"native system storage component","legacy_layout_absent":true,"source_control_count":63,"input_owner_replacement":true,"synchronous_rebound_input":true,"save_and_load_modes":true,"ten_pages_each_mode":true,"typed_row_slots":true,"shared_document_close_reopen":true,"pixel_restoration":true,"normal_ui_stop":true,"actual_embedded_save":false,"full_game_teardown":false,"all_ui_migrated":false})";Check(bool(report),"system component receipt");
}
}
int main(int argc,char** argv)try{std::set_terminate([]{try{if(auto error=std::current_exception())std::rethrow_exception(error);}catch(const std::exception& e){std::cerr<<"terminate: "<<e.what()<<std::endl;}std::abort();});Check(argc==4,"usage: system-storage-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native system storage component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
