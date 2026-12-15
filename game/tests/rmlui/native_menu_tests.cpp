#include "ui/rmlui/host/win32_ui.h"
#include "core/characters/player_display_settings.h"
#include "ports/windows_rw/application/native_main_menu_controller.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/saves/native_dialog_settings_file_writer.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/introduction_view.h"
#include "ui/game/slot_list_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <array>
#include <algorithm>
#include <bit>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <cmath>
#include <stdexcept>

namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void Run(const std::filesystem::path& root, const std::string& assets,
         const std::filesystem::path& output) {
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;
    Check(frame.Start(800,600) && !IsWindowVisible(frame.window), "hidden native game device");
    RECT client_bounds{0,0,800,600};
    Check(AdjustWindowRect(&client_bounds,WS_OVERLAPPEDWINDOW,FALSE) &&
        SetWindowPos(frame.window,nullptr,0,0,client_bounds.right-client_bounds.left,client_bounds.bottom-client_bounds.top,
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"hidden original-size input client");
    struct Filesystem {
        bool ready=RtFSManagerOpen(8)!=FALSE;
        ~Filesystem(){ if(ready) RtFSManagerClose(); }
    } filesystem;
    Check(filesystem.ready, "native filesystem");
    pal4::NativeCeguiUiSession ui;
    Check(ui.Start(root,800,600), "native UI session");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") &&
          ui.InitializeWidgetRendering(root) &&
          ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") &&
          ui.LoadImageset(root,"gamedata\\ui\\imagesets\\gy_0.imageset") &&
          ui.LoadOriginalMainLayout(), "legacy child page resources");
    pal4::NativeGameDatabase database;
    Check(database.Load(root), "real GameDB");
    pal4::NativeDialogSettingsSnapshot settings;
    // Any settings write is confined to the evidence directory.
    pal4::NativeDialogSettingsFileWriter writer(output, settings);
    std::array<unsigned,0x224/4> manager{};
    manager[0x198/4]=ui.SystemAddress();
    const auto owner=reinterpret_cast<unsigned>(manager.data());
    pal4::NativeMainMenuController* controller{};
    bool fail_introduction_asset{};
    bool replace_thumbnail{};
    bool fail_thumbnail{};
    pal4::NativeEventHandlerArray active(
        [&](auto member,auto slot){Check(controller && controller->OwnsActivity(member),"child callback owner");return controller->Callback(member,slot);},
        [&](auto member,auto slot,auto event){Check(controller && controller->OwnsActivity(member),"child input owner");return controller->Predicate(member,slot,event);});
    ui.BindActiveHandlers(active);
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(
        static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()), assets,
        (output/"rmlui.log").string(), [&](int button){ui.RecordMainMenuButtonClick(button);},
        [&](std::string_view member){
            if(fail_thumbnail&&member=="save/0.png")return std::optional<std::vector<std::uint8_t>>{{0,1,2,3}};
            if(replace_thumbnail&&member=="save/0.png")return ui.ReadUiResource("save/1.png");
            if(fail_introduction_asset && member=="layouts/IntroductionWindow.xml")
                throw std::runtime_error("injected Introduction resource failure");
            return ui.ReadUiResource(member);},
        [&]{return settings.State().Word(0x28u)>0;}));
    {
        pal4::NativeMainMenuController menu(ui,root,owner);controller=&menu;
        std::shared_ptr<pal4::NativeCommonDialogLayout> load_prompt;
        menu.BindLoadWindow(database,settings.State(),writer,active,
            [&]{if(!load_prompt)load_prompt=std::make_shared<pal4::NativeCommonDialogLayout>(GetModuleHandleA("CEGUIBase.dll"),ui,root);return load_prompt;},
            [](auto,auto){});
        Check(ui.CurrentLoadPage()==-1&&!ui.UiPresentation()->LoadListVisible(),"unopened Load page was published early");
        const auto input=[&](unsigned key,unsigned flags=0u){
            Check(ui.ProcessFrameMessage(owner,frame.window,WM_KEYDOWN,key,flags),"RmlUi native key consumed");
            Check((manager[0x220/4]&255u)==1u,"real UI manager handled flag");
        };
        const auto child_escape=[&]{std::array<unsigned,5> event{};event[4]=1;
            Check(active.Size()>0 && active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data())),"legacy child Escape");
            Check(!menu.TakeAction(),"child close queued a game action");};
        const auto draw=[&](const char* name){
            Check(ui.AdvanceTime(0) && frame.Begin() && ui.Render(),"native camera renders mixed session");
            const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"native framebuffer readback");
            std::ofstream image(output/name,std::ios::binary);
            image.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));
            Check(bool(image),"native capture");
            return pixels;
        };
        const auto root_hidden=[&]{
            const auto visible=pal4::detail::Export<bool (__thiscall*)(const void*,bool)>(GetModuleHandleA("CEGUIBase.dll"),"?isVisible@Window@CEGUI@@QBE_N_N@Z");
            Check(!visible(reinterpret_cast<void*>(ui.MainRootAddress()),false),"legacy main layout became active");
        };
        Check(ui.ShowMainLayout() && active.Size()==0,"RmlUi show creates no legacy main activity");
        root_hidden();const auto menu_pixels=draw("native-menu.rgba");
        Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEMOVE,0,MAKELPARAM(120,405))&&
              menu.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(120,405)),"main button pressed preview");
        const auto pressed_pixels=draw("native-menu-pressed.rgba");
        const auto red_text=[](const auto& pixels){unsigned count{};for(unsigned y=392;y<425;++y)for(unsigned x=65;x<155;++x){const auto p=(y*800+x)*4;if(pixels[p]>140&&pixels[p+1]<90&&pixels[p]>pixels[p+1]*1.5&&pixels[p]>pixels[p+2]*1.5)++count;}return count;};
        Check(red_text(pressed_pixels)>red_text(menu_pixels)+10,"pressed label did not render its red gradient");
        Check(menu.ProcessMouseMessage(frame.window,WM_KILLFOCUS,0,0)&&!menu.TakeAction(),"pressed preview cancels without starting game");
        Check(ui.HideMainLayout()&&ui.ShowMainLayout(),"restore original menu after pressed preview");
        {
            // Exercise the real menu/modal/pointer route with the actual font
            // and button resources. SDK mode changes have a separate real
            // device contract; this fixture only verifies queued requests.
            using namespace pal4::portable;
            PlayerDisplaySettings accepted;std::optional<PlayerDisplaySettings> requested;unsigned requests{};
            auto* presentation=ui.UiPresentation();
            Check(presentation->QueryControl("MainWindow/logo").visible,"original main-menu logo is present");
            presentation->BindPlayerDisplaySettings([&]{return accepted;},[]{return std::vector<PlayerDisplayMode>{{800,600},{1280,800},{1280,720}};},
                [&](const auto& value){requested=value;++requests;});
            presentation->BindPlayerSettingsOptions([]{return std::vector<PlayerMonitor>{{"screen1","主显示器 1 · 1920×1080"},{"screen2","显示器 2 · 1920×1080"}};},[]{return std::vector<PlayerSettingOption>{
                {"MusicVolume","Audio","音乐音量",{"30%","40%","50%"},0},{"SoundVolume","Audio","音效音量",{"80%","90%","100%"},0},{"VoiceEnabled","Audio","剧情配音",{"关闭","开启"},1},
                {"Sequence","Game","行动条显示",{"我方","敌方","全部"},2},{"AutoSave","Game","自动存档",{"关闭","开启","询问"},0},{"ClipDistance","Game","场景视距",{"远","近"},1},{"Tutorial","Game","游戏引导",{"关闭","开启"},1},
                {"ControllerEnabled","Controller","现代手柄操作",{"关闭","开启"},1},{"LeftDeadzone","Controller","左摇杆死区",{"24%","25%"},0},{"RightDeadzone","Controller","右摇杆死区",{"27%","28%"},0},{"InvertCameraX","Controller","反转镜头水平轴",{"关闭","开启"},0},{"InvertCameraY","Controller","反转镜头垂直轴",{"关闭","开启"},0},{"ControllerBackend","Controller","连接方式",{"SDL2"},0,false}};},[](const auto&){});
            (void)ui.ProcessFrameMessage(owner,frame.window,WM_MOUSEMOVE,0,MAKELPARAM(1,1));
            Check(presentation->QueryControl("MainWindow/BtnPicture").visible&&presentation->ActivateControl("MainWindow/BtnPicture"),"shared main menu Settings entry");
            Check(presentation->QueryControl("PlayerSettings/SettingsRoot").visible,"settings modal did not open");
            draw("native-player-settings.rgba");
            for(const auto* tab:{"Audio","Game","Controller"}){Check(presentation->ActivateControl("PlayerSettings/Tab"+std::string(tab)),"settings tab pointer");draw(("native-player-settings-"+std::string(tab)+".rgba").c_str());}
            Check(presentation->ActivateControl("PlayerSettings/TabDisplay"),"settings return display");
            Check(presentation->ActivateControl("PlayerSettings/NextMonitor")&&
                  presentation->ActivateControl("PlayerSettings/NextResolution")&&presentation->ActivateControl("PlayerSettings/ApplySettings"),"settings actual pointer Apply");
            Check(requests==1&&requested&&requested->monitor=="screen2"&&requested->width==1280&&requested->height==800,"settings did not preserve the selected monitor identity and display mode");
            presentation->CompletePlayerDisplaySettings(false,"测试：模式应用失败，当前显示保持不变",accepted);
            Check(presentation->QueryControl("PlayerSettings/SettingsRoot").visible,"failed apply closed settings");
            draw("native-player-settings-failure.rgba");
            Check(presentation->ActivateControl("PlayerSettings/ApplySettings")&&requests==2,"settings failure prevented retry");
            accepted=*requested;presentation->CompletePlayerDisplaySettings(true,"设置已应用",accepted);
            draw("native-player-settings-applied.rgba");
            Check(presentation->ActivateControl("PlayerSettings/CloseSettings")&&!presentation->QueryControl("PlayerSettings/SettingsRoot").visible,"settings Back did not restore menu");
            presentation->BindPlayerDisplaySettings({},{},{});
            presentation->BindPlayerSettingsOptions({},{},{});
        }
        Check(!ui.HasLoadingLayout() && ui.ShowOriginalLoadingLayout(root) && ui.HasLoadingLayout(),"native RmlUi Loading preparation");
        const auto zero=draw("native-loading-zero.rgba");
        Check(ui.UpdateLoadingProgress(0.5f),"native Loading half progress");
        const auto half=draw("native-loading-half.rgba");
        Check(ui.UpdateLoadingProgress(1.f),"native Loading full progress");
        const auto full=draw("native-loading-full.rgba");
        Check(zero!=half && half!=full && !ui.UpdateLoadingProgress(-1.f),"native Loading progress pixels or validation");
        input(VK_RETURN);Check(!menu.TakeAction(),"Loading input clicked through to menu");
        const auto module=GetModuleHandleA("CEGUIBase.dll");
        const auto manager_ptr=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        pal4::detail::NativeString loading_root(module,"loading/Root");
        Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,
            "?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager_ptr,loading_root.Data()),"legacy Loading was created on the RmlUi path");
        Check(ui.HideLoadingLayout() && !ui.UiPresentation()->LoadingVisible(),"native Loading closes");
        Check(draw("native-menu-after-loading.rgba")==menu_pixels,"Loading close did not restore unchanged menu pixels");
        Check(ui.ShowOriginalLoadingLayout(root),"native Loading reopens");
        Check(draw("native-loading-reopen.rgba")==zero,"native Loading reopen did not reset original progress");
        Check(ui.HideLoadingLayout(),"native Loading final close");
        unsigned global_keys{};
        Check(ui.BindKeyboardHandlers([&](unsigned event){
            const auto scan=*reinterpret_cast<const unsigned*>(event+16);
            if(scan==66 || scan==67){++global_keys;return true;}
            return active.Size()>0 && active.DispatchKeyDown(active.GetLast(),event);
        },[&](unsigned event){return active.Contains(event);}),"native global hotkey subscription");
        input(VK_F8);input(VK_F9);Check(global_keys==2,"global screenshot/timer hotkey routing");
        input(VK_DOWN);input(VK_UP);
        for (const auto message : {WM_LBUTTONDOWN, WM_KILLFOCUS, WM_LBUTTONUP})
            Check(menu.ProcessMouseMessage(frame.window,message,0,0),"native focus cancellation message");
        Check(!menu.TakeAction(),"focus loss synthesized native menu command");
        input(VK_RETURN,1u<<30);Check(!menu.TakeAction(),"repeat Enter generated command");
        input(VK_RETURN);
        auto action=menu.TakeAction();Check(action && action->kind==pal4::NativeMenuActionKind::start_new_game && !menu.TakeAction(),"native NewGame command exactly once");
        Check(ui.HideMainLayout() && ui.ShowMainLayout(),"native title re-entry");
        input(VK_DOWN);
        fail_thumbnail=true;bool failed_load{};
        try{input(VK_RETURN);}catch(const std::runtime_error& e){failed_load=std::string_view(e.what())=="invalid original save thumbnail";}
        Check(failed_load&&active.Size()==0&&!ui.UiPresentation()->LoadListVisible()&&!menu.TakeAction(),"failed Load left active input or a partial presentation");
        fail_thumbnail=false;Check(ui.ShowMainLayout(),"restore caller title after failed load resource");
        Check(menu.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,MK_LBUTTON,0) &&
              menu.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,0),"native mouse Load input");
        Check(active.Size()==1 && ui.LoadRowCount()==10 && ui.CurrentLoadPage()==0 && !menu.TakeAction(),"RmlUi Load opens real native rows synchronously");
        root_hidden();const auto load_pixels=draw("native-load.rgba");
        {
            Check(!ui.LoadControls().Read(0x54u),"new load exposes no legacy controls");
            const auto view=ui.UiPresentation()->LoadList();Check(view&&view->Presented(),"RmlUi load list owner");const auto snapshot=view->Snapshot();
            Check(snapshot.area==std::array<float,4>{24,392,2,604}&&snapshot.page_size==368&&snapshot.row_height==92,"source/native list geometry");
            std::ofstream oracle(output/"load-list-oracle.json");oracle<<"{\"area\":["<<snapshot.area[0]<<','<<snapshot.area[1]<<','<<snapshot.area[2]<<','<<snapshot.area[3]<<"],\"page_size\":"<<snapshot.page_size<<",\"row_height\":"<<snapshot.row_height<<"}";
            pal4::detail::NativeString root_name(module,"loadWindow/Root");
            Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager_ptr,root_name.Data()),"new Load created a legacy layout");
            int empty_slot=-1;const auto find_empty=[&]{const auto& summaries=menu.PageSummaries();for(unsigned i=0;i<10;++i)if(!summaries[i]&&empty_slot<0)empty_slot=ui.CurrentLoadPage()*10+int(i);};find_empty();
            for(int page=1;page<10;++page){input(VK_RIGHT);Check(ui.CurrentLoadPage()==page&&ui.LoadRowCount()==10,"native keyboard page switch");find_empty();}
            for(unsigned row=1;row<10;++row)input(VK_DOWN);
            Check(view->Snapshot().hover==9&&view->Snapshot().scroll>0,"last row and keyboard scroll");
            Check(empty_slot>=0,"original save corpus needs a missing-slot case");
            for(int page=8;page>=empty_slot/10;--page)input(VK_LEFT);
            while(view->Snapshot().hover>0)input(VK_UP);
            for(int row=0;row<empty_slot%10;++row)input(VK_DOWN);
            Check(!menu.PageSummaries()[empty_slot%10],"actual missing save selected");
            input(VK_RETURN);Check(!menu.LoadConfirmationVisible()&&!menu.TakeAction(),"empty slot generated load confirmation");
            draw("native-load-empty-bottom.rgba");
            for(int page=ui.CurrentLoadPage()-1;page>=0;--page){input(VK_LEFT);Check(ui.CurrentLoadPage()==page,"native previous page");}
            while(view->Snapshot().hover>0)input(VK_UP);
            Check(draw("native-load-page-return.rgba")==load_pixels,"page roundtrip changed restored list pixels");
            Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA)),0),"native list wheel down");
            Check(view->Snapshot().scroll>0,"native wheel did not scroll");
            const auto scrolled=draw("native-load-wheel-down.rgba");
            for(unsigned y=0;y<600;++y)for(unsigned x=0;x<800;++x){
                const bool text=x>=81&&x<683&&y>=118&&y<486;
                const bool bar=x>=683&&x<715&&y>=94&&y<488;
                if(!text&&!bar){const auto p=(y*800+x)*4;Check(std::equal(scrolled.begin()+p,scrolled.begin()+p+4,load_pixels.begin()+p),"scrolling escaped original list/body clip");}
            }
            Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0)&&view->Snapshot().scroll==0,"native wheel back to top");
            Check(draw("native-load-wheel-return.rgba")==load_pixels,"wheel return changed list pixels");
            const auto pointer=[&](int x,int y,unsigned message){Check(menu.ProcessMouseMessage(frame.window,message,0,MAKELPARAM(x,y)),"ordinary load pointer message");};
            // Original XML: list left79/top94/width636; its up button is24px.
            pointer(699,126,WM_MOUSEMOVE);pointer(699,126,WM_LBUTTONDOWN);
            pointer(699,206,WM_MOUSEMOVE);pointer(699,206,WM_LBUTTONUP);
            Check(view->Snapshot().scroll>0&&!menu.LoadConfirmationVisible(),"original-skinned thumb did not drag or clicked a slot");
            for(unsigned i=0;i<20 && view->Snapshot().scroll>0;++i)
                Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0),"thumb reset wheel");
            pointer(0,0,WM_MOUSEMOVE);Check(draw("native-load-thumb-return.rgba")==load_pixels,"thumb return changed list pixels");
            replace_thumbnail=true;input(VK_RIGHT);input(VK_LEFT);
            const auto replaced=draw("native-load-thumbnail-replaced.rgba");Check(replaced!=load_pixels,"same-path save thumbnail refresh reused cached pixels");
            for(unsigned y=0;y<600;++y)for(unsigned x=0;x<800;++x)if(!(x>=576&&x<674&&y>=126&&y<201)){
                const auto p=(y*800+x)*4;Check(std::equal(replaced.begin()+p,replaced.begin()+p+4,load_pixels.begin()+p),"thumbnail replacement changed pixels outside its original row image rectangle");}
            replace_thumbnail=false;input(VK_RIGHT);input(VK_LEFT);
            Check(draw("native-load-thumbnail-restored.rgba")==load_pixels,"thumbnail replacement did not restore source pixels");
            pointer(250,165,WM_MOUSEMOVE);pointer(250,165,WM_LBUTTONDOWN);
            Check(menu.ProcessMouseMessage(frame.window,WM_KILLFOCUS,0,0),"load focus loss");pointer(250,165,WM_LBUTTONUP);
            Check(!menu.LoadConfirmationVisible()&&!menu.TakeAction(),"focus-cancelled save card clicked");

        }
        Check(menu.PageSummaries()[0].has_value(),"original first-page save required for confirmation consumer");
        const auto card_click=[&]{
            RECT client{};Check(GetClientRect(frame.window,&client)!=FALSE,"load card client");
            const float scale=std::min(client.right/800.f,client.bottom/600.f);
            const auto position=MAKELPARAM(int(std::lround((client.right-800*scale)/2+250*scale)),
                                         int(std::lround((client.bottom-600*scale)/2+165*scale)));
            for(const auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})
                Check(menu.ProcessMouseMessage(frame.window,message,0,position),"actual original save card input");
        };
        const auto prior_slot=settings.State().Word(44u);
        card_click();Check(menu.LoadConfirmationVisible() && load_prompt && !load_prompt->RootAddress() &&
            !menu.TakeAction(),"save card opens RmlUi prompt without queuing restore");
        draw("native-load-confirmation.rgba");
        Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_ESCAPE,0) &&
              ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_ESCAPE,0),"ordinary load prompt cancel");
        Check(!menu.LoadConfirmationVisible() && active.Size()==1 && !menu.TakeAction() &&
              settings.State().Word(44u)==prior_slot,"cancel preserves original load list and settings");
        card_click();Check(menu.LoadConfirmationVisible(),"cancelled save card reopens confirmation");
        Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_RETURN,0) &&
              ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_RETURN,0),"ordinary load prompt confirm");
        action=menu.TakeAction();Check(action && action->kind==pal4::NativeMenuActionKind::load_slot && action->slot==0 &&
            !menu.TakeAction() && !menu.LoadConfirmationVisible(),"real save callback queues exactly one original slot");
        Check(active.Size()==0 && !ui.UiPresentation()->Visible()&&!ui.UiPresentation()->LoadList()->Snapshot().document_open,"confirmed load retires list document and menu presentation");
        Check(ui.ShowMainLayout(),"return to title after observing native load request");
        settings.State().SetWord(44u,6u);settings.State().SetWord(48u,std::bit_cast<unsigned>(276.f));
        input(VK_RETURN);Check(active.Size()==1&&ui.UiPresentation()->LoadListVisible(),"Load reopens after confirmed request");
        Check(ui.UiPresentation()->LoadList()->Snapshot().hover==6&&ui.UiPresentation()->LoadList()->Snapshot().scroll==276.f,"Load reopens at the original saved row and scroll position");
        draw("native-load-reopen-scroll.rgba");
        (void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_ESCAPE,0);
        (void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_ESCAPE,0);
        Check(active.Size()==0&&ui.UiPresentation()->Visible()&&!ui.UiPresentation()->LoadListVisible()&&!menu.TakeAction(),"ordinary Load Escape returns to title");
        input(VK_RETURN);Check(active.Size()==1,"Load reopens after Escape");
        for(const auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})
            Check(menu.ProcessMouseMessage(frame.window,message,0,MAKELPARAM(774,575)),"ordinary Load close button");
        Check(active.Size()==0&&ui.UiPresentation()->Visible()&&!ui.UiPresentation()->LoadListVisible()&&!menu.TakeAction(),"Load Close did not release its activity");

        for(unsigned n=0;n<4;++n)input(VK_DOWN);
        fail_introduction_asset=true;bool failed_open{};
        try{input(VK_RETURN);}catch(const std::runtime_error& error){
            failed_open=std::string_view(error.what())=="injected Introduction resource failure";
        }
        Check(failed_open && active.Size()==0 && !ui.UiPresentation()->IntroductionVisible(),"failed About left a partial view or active input");
        fail_introduction_asset=false;Check(ui.ShowMainLayout(),"About failure restores caller menu");
        input(VK_RETURN);Check(active.Size()==2 && ui.UiPresentation()->IntroductionVisible(),"RmlUi About opens actual native controller and both activity members");
        root_hidden();draw("native-about.rgba");
        {
            pal4::detail::NativeString about_root(module,"IntroductionWindow/Root");
            Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,
                "?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager_ptr,about_root.Data()),"RmlUi About created a CEGUI root");
        }
        const auto pointer=[&](float x,float y,unsigned message){
            RECT bounds{};Check(GetClientRect(frame.window,&bounds)!=FALSE,"About pointer client");
            const float scale=std::min(bounds.right/800.f,bounds.bottom/600.f);
            Check(menu.ProcessMouseMessage(frame.window,message,0,MAKELPARAM(
                int(std::lround((bounds.right-800*scale)/2+x*scale)),int(std::lround((bounds.bottom-600*scale)/2+y*scale)))),"About ordinary pointer message");
        };
        const auto click=[&](float x,float y){pointer(x,y,WM_MOUSEMOVE);pointer(x,y,WM_LBUTTONDOWN);pointer(x,y,WM_LBUTTONUP);};
        const auto about_key=[&](unsigned key){
            (void)ui.ProcessFrameMessage(owner,frame.window,WM_KEYDOWN,key,0);
            (void)ui.ProcessFrameMessage(owner,frame.window,WM_KEYUP,key,0);
            Check(!menu.TakeAction(),"About input queued a game action");
        };
        constexpr unsigned ids[4][5]{{1,2},{8,9,10,11},{3,4,5,6,7},{12,13,14,15,16}};
        constexpr unsigned counts[]{2,4,5,5};const float main_x[]{111,243,365,495};unsigned visited{};
        std::ofstream about_report(output/"about-models.json");about_report<<"{\"records\":[";
        for(unsigned group=0;group<4;++group){
            click(main_x[group],25);
            for(unsigned slot=0;slot<counts[group];++slot){
                if(slot)click(206+97.f*slot,148);
                Check(ui.UiPresentation()->IntroductionRecordId()==ids[group][slot],"About actual GameDB selection");
                const auto top_pixels=draw(("native-about-record-"+std::to_string(ids[group][slot])+".rgba").c_str());
                const auto top=ui.UiPresentation()->IntroductionSnapshot();Check(top.visible && !top.lines.empty(),"About native formatted body");
                if(visited++)about_report<<',';
                about_report<<"{\"id\":"<<ids[group][slot]<<",\"width\":"<<top.viewport_width-37<<",\"height\":"<<top.viewport_height
                    <<",\"content_height\":"<<top.content_height<<",\"lines\":[";
                for(std::size_t n=0;n<top.lines.size();++n){if(n)about_report<<',';about_report<<std::quoted(top.lines[n]);}about_report<<"]}";
                about_key(VK_DOWN);Check(ui.UiPresentation()->IntroductionSnapshot().scroll==std::min(10.f,top.maximum),"About original Down scroll");
                about_key(VK_UP);Check(ui.UiPresentation()->IntroductionSnapshot().scroll==0,"About original Up scroll");
                if(group==0 && slot==0) {
                    Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-12000),0),"About ordinary wheel down");
                    Check(ui.UiPresentation()->IntroductionSnapshot().scroll==top.maximum,"About wheel reaches bottom");
                    const auto bottom_pixels=draw("native-about-scroll-bottom.rgba");Check(bottom_pixels!=top_pixels,"About scroll changed no actual pixels");
                    for(unsigned y=0;y<600;++y)for(unsigned x=0;x<800;++x) {
                        if(x>=112&&x<698&&y>=166&&y<468)continue;
                        for(unsigned c=0;c<4;++c)Check(top_pixels[(std::size_t(y)*800+x)*4+c]==bottom_pixels[(std::size_t(y)*800+x)*4+c],"About text escaped viewport");
                    }
                    Check(menu.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,12000),0),"About ordinary wheel up");
                    Check(draw("native-about-scroll-restored.rgba")==top_pixels,"About wheel top did not restore pixels");
                }
            }
        }
        about_report<<"],\"visited\":"<<visited<<'}';about_report.close();Check(bool(about_report)&&visited==16,"About model evidence");
        about_key(VK_RETURN);Check(ui.UiPresentation()->IntroductionRecordId()==16,"About panel Enter changed root navigation");
        about_key(VK_ESCAPE);Check(active.Size()==1 && !ui.UiPresentation()->IntroductionPanelVisible(),"About first Esc releases only panel");
        about_key(VK_RIGHT);about_key(VK_RETURN);Check(active.Size()==2 && ui.UiPresentation()->IntroductionRecordId()==1,"About root wrap and panel reopen");
        pointer(774,575,WM_LBUTTONDOWN);Check(menu.ProcessMouseMessage(frame.window,WM_KILLFOCUS,0,0),"About focus cancel");pointer(774,575,WM_LBUTTONUP);
        Check(ui.UiPresentation()->IntroductionVisible() && active.Size()==2,"cancelled About close fired");
        about_key(VK_ESCAPE);about_key(VK_ESCAPE);
        Check(active.Size()==0 && ui.UiPresentation()->Visible() && !ui.UiPresentation()->IntroductionVisible(),"About returns to RmlUi exactly once");
        input(VK_RETURN);Check(active.Size()==2 && ui.UiPresentation()->IntroductionRecordId()==1,"About reopen resets original group");
        click(774,575);Check(active.Size()==0 && !ui.UiPresentation()->IntroductionVisible(),"About ordinary Close releases both activities");
        for(unsigned n=0;n<3;++n)input(VK_UP);
        input(VK_RETURN);action=menu.TakeAction();
        Check(action && action->kind==pal4::NativeMenuActionKind::exit_game && !menu.TakeAction(),"native Exit command exactly once");
        Check(ui.HideMainLayout(),"native menu shutdown");
        ui.ClearKeyboardHandlers();
    }
    controller=nullptr;Check(active.Size()==0&&!ui.UiPresentation()->LoadList(),"native menu child activity or Load view leak");active.ReleaseStorage();
    ui.UnbindActiveHandlers();
    ui.Stop();
    std::ofstream receipt(output/"receipt.json");
    receipt << R"({"status":"passed","pointer_bits":32,"hidden_window":true,"real_renderware_device":true,"legacy_main_hidden":true,"new_game_command":true,"load_rows_and_return":true,"rmlui_load_list":true,"legacy_load_not_created":true,"load_pages_tested":10,"load_empty_slot_ignored":true,"load_thumb_and_focus_cancel":true,"rmlui_load_confirmation_cancel_reopen_confirm":true,"about_and_return":true,"rmlui_about":true,"about_records":16,"legacy_about_not_created":true,"exit_command":true,"rmlui_loading_progress_and_reopen":true,"legacy_loading_not_created":true,"actual_new_game_or_archive_restore":false,"all_ui_migrated":false})";
}
}
int main(int argc,char** argv) try {
    Check(argc==4,"usage: native-menu-tests GAME_ROOT CONVERTED_UI OUTPUT");
    pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native RmlUi menu");
    std::cout << "PASS native RmlUi menu commands, real Load/About return, legacy root hidden\n";return 0;
} catch(const std::exception& e) { std::cerr << e.what() << '\n';return 1; }
