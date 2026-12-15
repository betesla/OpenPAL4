#include "ui/rmlui/host/win32_ui.h"
#include "core/saves/native_save_window.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_common_dialog_layout.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_game_save_summary.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "ui/game/slot_list_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <bit>
#include <fstream>
#include <iostream>
#include <vector>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output){
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden save device");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,
        bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"save pointer client");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"save filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&
        ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout(),"save original resources");
    pal4::NativeGameDatabase db;Check(db.Load(root),"save GameDB");
    bool fail_thumbnail{};
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,(output/"rmlui.log").string(),
        [](int){throw std::logic_error("save leaked menu input");},[&](auto member){
            if(fail_thumbnail&&member=="save/0.png")return std::optional<std::vector<std::uint8_t>>{{0,1}};
            return ui.ReadUiResource(member);
        }));Check(ui.HideMainLayout(),"hide save background menu");
    pal4::NativeSaveWindow* controller{};
    pal4::NativeEventHandlerArray active([&](auto member,auto slot){if(member==0xabcdu)return 1u;
        Check(controller&&member==controller->InputAddress(),"save callback owner");return controller->Callback(slot);},
        [&](auto member,auto slot,auto event)->std::uint8_t{if(member==0xabcdu)return 0u;
        Check(controller&&member==controller->InputAddress(),"save key owner");return controller->Predicate(slot,event);});
    (void)active.Insert(0xabcdu);ui.BindActiveHandlers(active);
    Check(ui.BindKeyboardHandlers([&](unsigned event){return active.Size()>0&&active.DispatchKeyDown(active.GetLast(),event);},
        [&](unsigned event){return active.Contains(event);}),"save ordinary keyboard binding");
    const auto key=[&](unsigned value){(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,value,0);(void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,value,0);if(controller)controller->RethrowError();};
    const auto click=[&](int x,int y){const auto position=unsigned((y<<16)|x);for(const auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})
        (void)ui.ProcessMouseMessage(frame.window,message,0,position);if(controller)controller->RethrowError();};
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"save frame");const auto pixels=frame.ReadPixels();
        std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));return pixels;};
    {
    const auto module=GetModuleHandleA("CEGUIBase.dll");pal4::NativeCommonDialogLayout confirmation(module,ui,root);
    pal4::DialogManagerState globals;globals.SetWord(44u,0);globals.SetWord(48u,0);
    unsigned state_id=2,captures{},returns{},settings{},saves{};int saved_slot=-1;std::vector<std::string> order;
    pal4::NativeSaveWindowServices services;
    services.current_state=[&]{return std::pair{0x1234u,state_id};};services.capture_raster=[&]{++captures;};
    services.event=[&](auto code,auto a,auto b){Check(code==0x8afdfcu&&!a&&!b,"save return event");++returns;};
    services.sound=[](auto,auto){};services.save_settings=[&]{++settings;order.emplace_back("settings");};
    services.save_slot=[&](int slot){Check(globals.Word(44u)==unsigned(slot),"save globals before backend");saved_slot=slot;++saves;order.emplace_back("slot");};
    std::array<unsigned,0x224/4> manager{};
    std::weak_ptr<pal4::portable::SlotListView> retired;
    {
        pal4::NativeSaveWindow save(ui,root,root,db,globals,active,confirmation,reinterpret_cast<unsigned>(manager.data()),std::move(services));controller=&save;
        auto view=ui.UiPresentation()->SaveList();Check(bool(view),"injected save view");retired=view;
        fail_thumbnail=true;bool failed{};try{save.SetVisible(true);}catch(const std::exception&){failed=true;}fail_thumbnail=false;
        Check(failed&&!save.Visible()&&!view->Presented()&&!view->Snapshot().document_open&&active.GetLast()==0xabcdu,"save show failure rollback");
        save.SetVisible(true);auto snap=view->Snapshot();Check(save.Visible()&&active.GetLast()==save.InputAddress()&&!captures&&snap.rows==10&&snap.page==0&&snap.hover==0,"save original visibility and initial rows");
        Check(snap.page_size==367&&snap.row_height==91.75f&&snap.area==std::array<float,4>{24,391,2,604},"source Save list geometry");
        {std::ofstream geometry(output/"geometry.json");geometry<<"{\"area\":["<<snap.area[0]<<','<<snap.area[1]<<','<<snap.area[2]<<','<<snap.area[3]<<"],\"page_size\":"<<snap.page_size<<",\"row_height\":"<<snap.row_height<<"}";}
        const auto initial=draw("save-list.rgba");
        for(int page=1;page<10;++page){key(VK_RIGHT);Check(view->Snapshot().page==page&&view->Snapshot().rows==10,"save original ten-page navigation");}
        key(VK_RIGHT);Check(view->Snapshot().page==9,"save right boundary");for(int page=8;page>=0;--page){key(VK_LEFT);Check(view->Snapshot().page==page,"save left navigation");}
        key(VK_LEFT);Check(view->Snapshot().page==0,"save left boundary");
        key(VK_DOWN);key(VK_UP);Check(view->Snapshot().hover==0&&!confirmation.Visible(),"hover movement must not open confirmation");
        Check(draw("save-restored.rgba")==initial,"save navigation restores exact pixels");
        // Source SaveWindow XML: pane origin (81,48), list top 36, row body top 24;
        // page1 center is (81+98,48+430+49.5). Use ordinary native pointer input.
        click(179,528);Check(view->Snapshot().page==1&&!confirmation.Visible(),"save mouse page button");
        key(VK_LEFT);click(300,154);Check(view->Snapshot().page==0&&view->Snapshot().hover==0&&confirmation.Visible(),"save mouse row confirmation");key(VK_ESCAPE);
        const auto position=unsigned((154<<16)|300);
        (void)ui.ProcessMouseMessage(frame.window,WM_MOUSEMOVE,0,position);
        (void)ui.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,unsigned(std::uint16_t(-120))<<16,position);
        Check(view->Snapshot().scroll==36.7f,"save original wheel step");
        (void)ui.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,120u<<16,position);Check(view->Snapshot().scroll==0,"save wheel restoration");
        key(VK_RETURN);Check(confirmation.Visible()&&!saves&&!settings,"save occupied prompt");draw("save-confirm.rgba");key(VK_ESCAPE);
        Check(!confirmation.Visible()&&save.Visible()&&!saves&&!settings&&!globals.Word(44u),"save cancellation changed service state");
        key(VK_RETURN);key(VK_RETURN);Check(saves==1&&settings==1&&saved_slot==0&&order==std::vector<std::string>{"settings","slot"}&&!confirmation.Visible(),"save confirmation exactly once in original service order");
        Check(view->Snapshot().rows==10&&view->Snapshot().hover==0,"save refresh after callback");
        pal4::NativeGameSaveSummaryReader summaries;int missing=-1;for(int i=0;i<100;++i)if(!summaries.ReadSlot(root,i)){missing=i;break;}Check(missing>=0,"fixture requires an empty slot");
        for(int i=0;i<missing/10;++i)key(VK_RIGHT);for(int i=0;i<missing%10;++i)key(VK_DOWN);
        key(VK_RETURN);Check(confirmation.Visible(),"empty save slot must remain selectable");key(VK_ESCAPE);Check(saves==1,"empty save cancellation called backend");
        globals.SetWord(44u,6);globals.SetWord(48u,std::bit_cast<unsigned>(276.f));key(VK_ESCAPE);Check(!save.Visible()&&!view->Snapshot().document_open&&active.GetLast()==0xabcdu,"save Escape/activity/document release");
        save.SetVisible(true);Check(view->Snapshot().hover==6&&view->Snapshot().scroll==276.f,"save reopen restores original position");
        (void)draw("save-scroll.rgba");
        click(774,575);Check(!save.Visible()&&!view->Snapshot().document_open,"save original Close mouse path");
        state_id=1;save.SetVisible(true);Check(captures==1,"save outside System captures scene");save.SetVisible(false);Check(returns==2,"save outside System sent return event");
        state_id=2;save.SetVisible(true);key(VK_RETURN);Check(confirmation.Visible(),"save pending prompt before replacement");
        confirmation.Show(U"Foreign replacement",4,{},[](auto,auto){});save.Close();save.Close();Check(confirmation.Visible()&&active.GetLast()==0xabcdu&&!save.Visible(),"save retirement canceled another owner or leaked activity");
        Check(!view->Snapshot().document_open,"save retirement document leak");view.reset();
    }
    controller=nullptr;Check(retired.expired()&&!ui.UiPresentation()->SaveList(),"save view owner leak");
    confirmation.Close();confirmation.ReleaseSelectionCallback();(void)active.Remove(0xabcdu);active.ReleaseStorage();
    using pal4::detail::Export;const auto wm=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    for(const auto* name:{"SaveWindow/Root","saveWindow/Root"}){pal4::detail::NativeString text(module,name);
        Check(!Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,text.Data()),"legacy Save layout created");}
    ui.UnbindActiveHandlers();
    }
    ui.Stop();std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","backend":"rmlui","pages":10,"original_save_services_reused":true,"cancel_and_confirm":true,"empty_slot_selectable":true,"settings_before_save":true,"ordinary_mouse_and_wheel":true,"failed_show_rollback":true,"document_and_owner_release":true,"actual_game_save":false,"original_visual_parity":false})";
}
}
int main(int argc,char** argv)try{Check(argc==4,"usage: native-save GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native RmlUi Save");std::cout<<"PASS RmlUi Save controller/input/services/lifetime\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
