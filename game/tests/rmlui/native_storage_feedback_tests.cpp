#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_sound_player.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/game/native_load_window.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/saves/native_dialog_settings_file_writer.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/slot_list_view.h"
#include "ui/game/system_menu_view.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"new storage feedback directory required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden storage feedback frame");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"storage feedback filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600),"original storage feedback session");const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    std::vector<std::string> sounds;
    std::array<float,2> row_point{},page_point{};
    std::vector<std::string> row_sounds,page_sounds;
    pal4::NativeUiSoundPlayer player(module,[&](auto file,auto flag){Check(flag==1,"original storage feedback gate");sounds.emplace_back(file);});
    Check(ui.LoadOriginalPuzzleFont(root)&&ui.InitializeWidgetRendering(root),"original storage feedback fonts/factories");
    for(const auto* name:{"OiramLook","biaoti_0","biaoti2_0","biaoti3_0","gy_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+name+".imageset").c_str()),"original explicit Main skins");
    Check(ui.LoadOriginalMainLayout(),"original feedback Main");
    {
    pal4::NativeGameDatabase database;Check(database.Load(root),"storage feedback actual database");
    pal4::NativeDialogSettingsSnapshot settings;pal4::NativeDialogSettingsFileWriter writer(out,settings);
    pal4::NativeLoadWindow* owner{};pal4::NativeEventHandlerArray active([&](auto,auto slot){Check(owner!=nullptr,"load activity owner");return owner->Callback(slot);},[&](auto,auto slot,auto event){Check(owner!=nullptr,"load input owner");return owner->Predicate(slot,event);});
    std::array<unsigned,0x224/4> manager{};ui.BindActiveHandlers(active);
    {
    pal4::NativeLoadWindow window(ui,root,database,settings.State(),writer,active,reinterpret_cast<unsigned>(manager.data()),[&]{return std::make_shared<pal4::NativeCommonDialogLayout>(module,ui,root);},[](auto,auto){},[](auto){throw std::logic_error("feedback oracle must not load a game");},[]{});owner=&window;
    Check(ui.ShowOriginalLoadLayout(root),"original Load layout");window.SetVisible(true);window.Populate(9,false);Check(ui.HideMainLayout(),"original Load hides Main");
    const auto controls=ui.LoadControls();auto* list=reinterpret_cast<void*>(controls.Read(0x54));Check(list!=nullptr,"original Load list");
    std::array<float,4> area{};pal4::detail::Export<void* (__thiscall*)(const void*,void*)>(GetModuleHandleW(L"OIRAMLOOK.dll"),"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(list,area.data());
    const auto position=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(reinterpret_cast<unsigned>(list));
    row_point={position.x+area[2]+8,position.y+area[0]+8};
    auto* system=reinterpret_cast<void*>(ui.SystemAddress());
    const auto move=pal4::detail::Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z");
    const auto down=pal4::detail::Export<bool (__thiscall*)(void*,unsigned)>(module,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto up=pal4::detail::Export<bool (__thiscall*)(void*,unsigned)>(module,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto selected=pal4::detail::Export<void* (__thiscall*)(const void*)>(module,"?getFirstSelectedItem@MultiColumnList@CEGUI@@QBEPAVListboxItem@2@XZ");
    const bool before=selected(list)!=nullptr;sounds.clear();
    (void)move(system,position.x+area[2]+8,position.y+area[0]+8);(void)down(system,0);const bool after_down=selected(list)!=nullptr;(void)up(system,0);const bool after_up=selected(list)!=nullptr;
    window.RethrowEventError();player.RethrowCallbackError();
    Check(window.HoveredSlot()==90&&!window.ConfirmationVisible(),"original row is the verified empty slot90");
    row_sounds=sounds;Check(!before&&after_down&&after_up&&row_sounds==std::vector<std::string>{"wa02.wav"},"original empty-card selection and default sound");
    std::ofstream report(out/"oracle.json");report<<"{\"selected_before\":"<<before<<",\"selected_after_down\":"<<after_down<<",\"selected_after_up\":"<<after_up<<",\"row_sounds\":[";
    for(unsigned i=0;i<sounds.size();++i)report<<(i?",":"")<<'"'<<sounds[i]<<'"';report<<"]}";
    std::cout<<"Load original selected="<<before<<','<<after_down<<','<<after_up<<" sounds=";for(const auto& s:sounds)std::cout<<s<<',';std::cout<<'\n';
    window.Cancel();sounds.clear();
    auto* page=reinterpret_cast<void*>(controls.Read(0x2c));const auto p=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(reinterpret_cast<unsigned>(page));
    page_point={p.x+*reinterpret_cast<const float*>(reinterpret_cast<unsigned>(page)+268u)/2,p.y+*reinterpret_cast<const float*>(reinterpret_cast<unsigned>(page)+272u)/2};
    (void)move(system,page_point[0],page_point[1]);(void)down(system,0);(void)up(system,0);window.RethrowEventError();player.RethrowCallbackError();
    page_sounds=sounds;Check(page_sounds==std::vector<std::string>{"wa01.wav"},"original page button default sound");
    window.SetVisible(false);window.Cancel();
    }
    owner=nullptr;Check(active.Size()==0,"original Load activity retired");active.ReleaseStorage();ui.UnbindActiveHandlers();
    }
    player.Close();ui.Stop();
    {
    pal4::NativeCeguiUiSession modern;Check(modern.Start(root,800,600)&&modern.PrepareUiResourceAccess(root),"source storage session");
    std::vector<std::string> order;
    modern.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("storage component does not use Main");},[&](auto member){return modern.ReadUiResource(member);}));
    modern.UiPresentation()->BindControlFeedback([&](pal4::SoundEvent event){order.emplace_back(pal4::DefaultUiSoundFile(event));});
    {
    pal4::NativeGameDatabase database;Check(database.Load(root),"source storage database");pal4::NativeDialogSettingsSnapshot settings;pal4::NativeDialogSettingsFileWriter writer(out,settings);
    pal4::NativeLoadWindow* owner{};pal4::NativeEventHandlerArray active([&](auto,auto slot){return owner->Callback(slot);},[&](auto,auto slot,auto event){return owner->Predicate(slot,event);});std::array<unsigned,0x224/4> manager{};modern.BindActiveHandlers(active);
    {
    pal4::NativeLoadWindow window(modern,root,database,settings.State(),writer,active,reinterpret_cast<unsigned>(manager.data()),[&]{return std::make_shared<pal4::NativeCommonDialogLayout>(GetModuleHandleW(L"CEGUIBase.dll"),modern,root);},[](auto,auto){},[](auto){throw std::logic_error("component must not load a game");},[]{});owner=&window;
    Check(modern.ShowOriginalLoadLayout(root),"source Load layout");window.SetVisible(true);window.Populate(9,false);const auto list=modern.UiPresentation()->LoadList();Check(bool(list),"source Load list owner");
    Check(order.empty(),"source initialization/programmatic hover is silent");
    const auto click=[&](const auto& point){list->PointerMove(point[0],point[1]);list->PointerDown();list->PointerUp();window.RethrowEventError();};
    click(row_point);Check(window.HoveredSlot()==90&&!window.ConfirmationVisible(),"source row is the same verified empty slot90");Check(order==row_sounds,"source empty-card click matches actual original feedback");order.clear();
    click(row_point);Check(order==row_sounds,"repeated selected-card click feedback");order.clear();
    click(page_point);Check(order==page_sounds&&list->Snapshot().page==0,"source page callback and feedback match original");order.clear();
    unsigned old_calls{},new_calls{};list->BindInput([&](auto){++old_calls;});list->PointerMove(page_point[0],page_point[1]);list->PointerDown();list->BindInput([&](auto){++new_calls;order.emplace_back("page");});list->PointerUp();
    Check(!old_calls&&!new_calls&&order.empty(),"replacement slot input cancels old gesture silently");click(page_point);Check(new_calls==1&&order==std::vector<std::string>{"page","wa01.wav"},"fresh slot input is synchronous before sound");order.clear();
    list->PointerMove(page_point[0],page_point[1]);list->PointerDown();list->PointerCancel();Check(order.empty(),"slot cancellation is silent");
    window.SetVisible(false);window.Cancel();
    }
    owner=nullptr;Check(active.Size()==0,"source Load activity retired");active.ReleaseStorage();modern.UnbindActiveHandlers();
    }
    {
    auto retiring=modern.UiPresentation()->CreateSlotList();std::weak_ptr<pal4::portable::SlotListView> observed=retiring;
    retiring->SetPresented(true);retiring->BindInput([&](auto event){Check(event.kind==pal4::portable::SlotListEvent::Kind::page,"retiring slot callback identity");order.emplace_back("retire");retiring->SetPresented(false);retiring.reset();});
    auto* dispatch=retiring.get();dispatch->PointerMove(page_point[0],page_point[1]);dispatch->PointerDown();dispatch->PointerUp();
    Check(!retiring&&observed.expired()&&order==std::vector<std::string>{"retire","wa01.wav"},"slot dispatch retains its last owner through callback and feedback, then releases it");order.clear();
    }
    {
    const auto system=modern.UiPresentation()->CreateSystemMenu();system->BindInput([&](unsigned index){Check(index==2,"source System options button");order.emplace_back("system");system->SetOptions(true);});system->SetPresented(true);
    const auto point=[](auto box){return std::array{box[0]+box[2]/2,box[1]+box[3]/2};};
    const auto click=[&](auto p){system->PointerMove(p[0],p[1]);system->PointerDown();system->PointerUp();};const auto options=point(system->ButtonRectangle(2));
    click(options);Check(order==std::vector<std::string>{"system","wa01.wav"},"System mode switch precedes button sound once");order.clear();
    system->BindOptions([&](unsigned){order.emplace_back("option");},{});click(point(system->OptionRectangle(0)));Check(order==std::vector<std::string>{"option","wa01.wav"},"option click callback then default sound");order.clear();
    system->SetOptions(false);system->SetEnabled(0,false);click(point(system->ButtonRectangle(0)));Check(order==std::vector<std::string>{"wa05.wav"},"disabled System button denies without an action");order.clear();
    system->SetEnabled(0,true);system->SetStorage(true);click(options);Check(order==std::vector<std::string>{"system","wa01.wav"}&&system->Snapshot().options,"embedded storage routes one parent action and one feedback across close");order.clear();
    system->BindInput([&](unsigned){order.emplace_back("close");system->SetPresented(false);});click(options);Check(order==std::vector<std::string>{"close","wa01.wav"}&&!system->Presented(),"closing System callback retains post-event feedback");order.clear();system->SetPresented(true);system->SetPresented(false);Check(order.empty(),"System reopen is silent");
    }
    Check(!modern.ResourceLoads()&&!modern.TextureLoads()&&!modern.GlyphTextureCreates()&&!modern.RenderCalls(),"source storage feedback uses no old assets/renderer");modern.UiPresentation()->BindControlFeedback({});modern.Stop();
    std::ofstream report(out/"receipt.json");report<<R"({"status":"passed","original_empty_card_selection":true,"original_row_sound":true,"original_page_sound":true,"source_load_controller":true,"programmatic_hover_silent":true,"repeated_row_click":true,"replacement_input_cancelled":true,"last_owner_retired":true,"system_main_options":true,"disabled_system_denial":true,"embedded_parent_dispatch_once":true,"close_reopen":true,"legacy_asset_loads":0,"actual_gameplay":false,"actual_audio":false,"all_ui_migrated":false})";
    }
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"storage feedback GAME_ROOT ASSETS NEW_OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("storage feedback");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
