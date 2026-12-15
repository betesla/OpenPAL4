#include "ui/rmlui/host/win32_ui.h"
#include "native_decoration_legacy_boundary.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_system_menu_decorations.h"
#include "core/resources/native_game_database.h"
#include "core/base/system_overlay_view.h"
#include "ui/game/system_menu_view.h"
#include "ui/game/inventory_view.h"
#include "ui/game/property_view.h"
#include "ui/game/role_state_view.h"
#include "ui/game/game_info_window.h"
#include "ui/game/frame_toolbar.h"
#include "ui/game/native_system_toolbar_actions.h"
#include "core/scripting/native_event_handler_array.h"
#include "ui/game/native_ui_sound_player.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "core/base/time_formatter.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "native_overlay_alpha_validation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <tuple>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
using FeedbackLog=std::vector<std::string>;
std::array<FeedbackLog,4> OriginalFeedback(const std::filesystem::path& root,pal4::test::NativeFrameSession& frame,pal4::rmlui::test::OverlayAlphaOracle& alpha,const std::filesystem::path& output){
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadOriginalPuzzleFont(root)&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"original overlay feedback prerequisites");
    for(const auto* set:{"biaoti_0","biaoti2_0","biaoti3_0","gy_0","zhujiemian_0","zi_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+set+".imageset").c_str()),"original source Main/overlay imagesets");
    Check(ui.LoadOriginalMainLayout()&&ui.EnsureOriginalSystemBoldFont()&&ui.HideMainLayout(),"original overlay Main/font prerequisites");
    std::array<unsigned,0x224/4> manager{};FeedbackLog order;std::array<FeedbackLog,4> traces;
    pal4::NativeUiSoundPlayer sound(GetModuleHandleW(L"CEGUIBase.dll"),[&](auto file,auto flag){Check(flag==1,"original overlay feedback flag");order.emplace_back("feedback:"+std::string(file));});
    {pal4::NativeSystemMenuDecorations decorations(ui,root,reinterpret_cast<unsigned>(manager.data()),pal4::NativeSystemMenuDecorationServices{
        [&](auto key,auto,auto){order.emplace_back(key==pal4::GameInfoWindow::kHelpEventKey?"help":"close");},[]{return 123;},[](auto){return std::string("Label");},[]{return 65u;},[]{return 3600u;}});
    Check(ui.LoadOriginalSystemToolbarLayout(root)&&ui.BindSystemToolbarParent(true)&&ui.SetSystemToolbarLayoutVisible(true)&&ui.BindSystemToolbarClickHandler([&](auto){order.emplace_back("toolbar");return true;}),"original overlay toolbar feedback");
    Check(decorations.HandleEvent(0x8b1394u,1,0)&&decorations.HandleEvent(0x8b13a0u,1,0)&&decorations.HandleEvent(0x8b13a4u,13,0),"original overlay visibility");
    const auto click=[&](unsigned button){Check(frame.Begin()&&ui.Render(),"original overlay feedback draw");(void)frame.ReadPixels();const auto module=GetModuleHandleA("CEGUIBase.dll");const auto origin=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(button);const auto w=*reinterpret_cast<const float*>(button+268),h=*reinterpret_cast<const float*>(button+272);auto* system=reinterpret_cast<void*>(ui.SystemAddress());(void)pal4::detail::Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(system,origin.x+w/2,origin.y+h/2);(void)pal4::detail::Export<bool (__thiscall*)(void*,int)>(module,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);(void)pal4::detail::Export<bool (__thiscall*)(void*,int)>(module,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);decorations.RethrowClickError();ui.RethrowSystemToolbarClickError();sound.RethrowCallbackError();};
    const std::array<unsigned,4> targets{*reinterpret_cast<const unsigned*>(decorations.InfoFrame()+40),*reinterpret_cast<const unsigned*>(decorations.ToolbarFrame()+40),ui.SystemToolbarButtons()[2],ui.SystemToolbarButtons()[6]};
    Check(frame.Begin()&&ui.Render(),"original Help alpha layout update");(void)frame.ReadPixels();alpha=pal4::rmlui::test::ReadOverlayAlpha(ui,targets[0],order,output);
    pal4::detail::Export<void (__thiscall*)(void*,bool)>(GetModuleHandleW(L"CEGUIBase.dll"),"?setEnabled@Window@CEGUI@@QAEX_N@Z")(reinterpret_cast<void*>(targets[3]),false);
    for(unsigned i=0;i<targets.size();++i){if(i==2)Check(decorations.HandleEvent(0x8b1394u,0,0)&&decorations.HandleEvent(0x8b13a0u,0,0)&&ui.BindSystemToolbarParent(true),"original toolbar is unobscured for independent pointer cases");order.clear();click(targets[i]);traces[i]=order;std::cerr<<"Original overlay "<<i<<":";for(const auto& entry:order)std::cerr<<" "<<entry;std::cerr<<std::endl;}
    ui.ClearSystemToolbarClickHandler();decorations.Close();}sound.Close();ui.Stop();return traces;
}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new overlay contract output");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden overlay device");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"overlay client size");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"overlay filesystem");
    pal4::rmlui::test::OverlayAlphaOracle alpha;const auto original_feedback=OriginalFeedback(root,frame,alpha,output);FeedbackLog feedback_order;std::function<void()> observe_feedback;
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout(),"overlay source resources");
    pal4::NativeGameDatabase database;Check(database.Load(root),"overlay GameDB");
    std::size_t source_png_reads{};
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,(output/"rmlui.log").string(),[](int){},[&](auto member){if(member.ends_with(".png"))++source_png_reads;return ui.ReadUiResource(member);}));
    ui.UiPresentation()->BindControlFeedback([&](pal4::SoundEvent event){feedback_order.emplace_back("feedback:"+std::string(pal4::DefaultUiSoundFile(event)));if(event==pal4::SoundEvent::Clicked&&observe_feedback)observe_feedback();});
    Check(ui.LoadOriginalSystemToolbarLayout(root)&&ui.HideMainLayout(),"overlay source toolbar");
    std::array<unsigned,0x224/4> manager{};int money=123456;unsigned seconds=65;
    std::vector<std::tuple<unsigned,unsigned,unsigned>> events;std::vector<unsigned> buttons;
    const auto create_decorations=[&]{return std::make_unique<pal4::NativeSystemMenuDecorations>(ui,root,reinterpret_cast<unsigned>(manager.data()),pal4::NativeSystemMenuDecorationServices{
        [&](auto key,auto first,auto second){events.emplace_back(key,first,second);feedback_order.emplace_back(key==pal4::GameInfoWindow::kHelpEventKey?"help":"close");},[&]{return money;},[&](unsigned key){const auto value=database.FindTableTextById("GameString",key);Check(bool(value),"overlay GameString");return std::string(*value);},[&]{return seconds;},[]{return 3600u;}});};
    auto decorations=create_decorations();
    struct Stop{pal4::NativeCeguiUiSession& ui;std::unique_ptr<pal4::NativeSystemMenuDecorations>& decorations;~Stop(){if(decorations){decorations->Close();decorations.reset();}ui.Stop();}} stop{ui,decorations};
    auto* presentation=ui.UiPresentation();auto& view=presentation->SystemOverlay();view.BindToolbar([&](unsigned index){buttons.push_back(index);feedback_order.emplace_back("toolbar");});
    const auto show=[&]{Check(ui.BindSystemToolbarParent(true)&&decorations->HandleEvent(0x8b1394u,1,0)&&decorations->HandleEvent(0x8b13a0u,1,0)&&decorations->HandleEvent(0x8b13a4u,13,0),"overlay original show events");};
    const auto hide=[&]{Check(decorations->HandleEvent(0x8b13a0u,0,0)&&decorations->HandleEvent(0x8b1394u,0,0)&&ui.BindSystemToolbarParent(false),"overlay original hide events");};
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"overlay only render");auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"overlay framebuffer");std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(file),"overlay capture");return pixels;};
    show();Check(!decorations->LegacyRootAddress("frameToolbar")&&!decorations->LegacyRootAddress("decorator")&&!decorations->LegacyRootAddress("gameInfo")&&pal4::rmlui::test::DecorationLegacyLayoutsAbsent(ui),"modern decorations created old source controls");Check(view.Snapshot().text[0]=="123456"&&view.Snapshot().text[2]==pal4::TimeFormatter::FormatSeconds(3665)&&view.Snapshot().text[4]==pal4::TimeFormatter::FormatSeconds(65),"overlay original money and clocks");
    {
        constexpr auto role="sysToolBar/Role";
        const auto state=presentation->QueryControl(role);
        Check(state.visible&&state.enabled,"named navigation resolves modern toolbar without a legacy window");
        Check(presentation->ActivateControl(role)&&buttons==std::vector<unsigned>{2},"named activation reaches the synchronous toolbar callback once");
        buttons.clear();feedback_order.clear();
        view.SetToolbarEnabled(2,false);
        Check(presentation->QueryControl(role).visible&&!presentation->QueryControl(role).enabled&&!presentation->ActivateControl(role)&&buttons.empty(),"named navigation denies disabled controls");
        view.SetToolbarEnabled(2,true);hide();
        Check(!presentation->QueryControl(role).visible&&!presentation->ActivateControl(role),"named navigation denies detached modern documents");
        show();view.PointerMove(400,300);events.clear();feedback_order.clear();
        Check(!presentation->QueryControl("missing/control").visible&&!presentation->ActivateControl("missing/control"),"unknown source control is unavailable");
        auto role_page=presentation->CreateRoleState();role_page->SetPresented(true);
        Check(presentation->QueryControl("roleStateWindow/Root").visible,"layout prefixes resolve original XML filename case differences");
        role_page->SetPresented(false);
    }
    pal4::rmlui::test::ValidateOverlayAlpha(view,[&](auto member){return ui.ReadUiResource(member);},alpha,output);
    for(unsigned i=0;i<3;++i){events.clear();feedback_order.clear();const auto start=i==1?alpha.opaque:alpha.transparent,end=i==2?alpha.opaque:alpha.transparent;view.PointerMove(start[0],start[1]);view.PointerDown();view.PointerMove(end[0],end[1]);view.PointerUp();Check(feedback_order==alpha.gestures[i]&&events.empty(),"transparent Help gesture matches actual original callbacks and feedback");}view.PointerCancel();events.clear();feedback_order.clear();
    const auto native_point=[](const auto& point){return unsigned((int(point[1])<<16)|int(point[0]));};
    for(unsigned i=0;i<3;++i){const auto start=i==1?alpha.opaque:alpha.transparent,end=i==2?alpha.opaque:alpha.transparent;events.clear();feedback_order.clear();
        (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_MOUSEMOVE,0,native_point(start));const bool consumed=presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONDOWN,MK_LBUTTON,native_point(start));
        Check(consumed==(i==1),"native host only captures Help on opaque source pixels");(void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_MOUSEMOVE,0,native_point(end));(void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONUP,0,native_point(end));
        Check(feedback_order==alpha.gestures[i]&&events.empty(),"native transparent Help gestures match original without callback replay");
    }view.PointerCancel();view.PointerMove(400,300);events.clear();feedback_order.clear();
    Check(view.Hit(alpha.opaque[0],alpha.opaque[1]),"Help cache release starts with source mask");const auto reads_before_close=source_png_reads;
    view.SetPresented(pal4::portable::SystemOverlayPanel::info,false);view.SetPresented(pal4::portable::SystemOverlayPanel::info,true);
    Check(view.Hit(alpha.opaque[0],alpha.opaque[1])&&source_png_reads>reads_before_close,"Help close releases mask pixels and reopen rereads original resource");
    const auto over_base=[&](auto base){base->SetPresented(true);events.clear();feedback_order.clear();
        for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})(void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,native_point(alpha.opaque));
        Check(events.size()==1&&feedback_order==original_feedback[0],"opaque Help remains accessible above a base page's blank canvas");base->SetPresented(false);events.clear();feedback_order.clear();};
    over_base(presentation->CreateSystemMenu());over_base(presentation->CreateEquipment());over_base(presentation->CreateProperty());over_base(presentation->CreateRoleState());view.PointerMove(400,300);
    ++seconds;money=234567;Check(decorations->HandleEvent(0x8b13a8u,0,0),"overlay original money refresh");decorations->UpdateClock();
    Check(view.Snapshot().text[0]=="234567"&&view.Snapshot().text[2]==pal4::TimeFormatter::FormatSeconds(3666)&&view.Snapshot().text[4]==pal4::TimeFormatter::FormatSeconds(66),"overlay live service refresh");
    view.SetToolbarEnabled(6,false);view.SetToolbarSelected(0,true);view.SetToolbarHighlighted(5,true);const auto baseline=draw("visible.rgba");
    ui.SetStorySpeedIndicator(2);
    Check(draw("visible.rgba")!=baseline,"RmlUi story-speed label renders through presentation");
    ui.SetStorySpeedIndicator(1);
    Check(draw("visible.rgba")==baseline,"normal speed retires the modern indicator without leftover pixels");
    const auto click=[&](pal4::portable::SystemOverlayPanel panel,unsigned index,bool cancel=false){const auto box=view.Rectangle(panel,index);const auto point=unsigned((int(box[1]+box[3]/2)<<16)|int(box[0]+box[2]/2));
        for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)(void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);(void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point);}};
    click(pal4::portable::SystemOverlayPanel::info,0,true);Check(events.empty(),"overlay cancelled Help");view.PointerMove(400,300);Check(draw("cancelled.rgba")==baseline,"cancelled source gesture preserves overlay document order and pixels");click(pal4::portable::SystemOverlayPanel::info,0);Check(feedback_order==original_feedback[0],"Help actual original default feedback order");feedback_order.clear();
    Check(events.size()==1&&std::get<0>(events.back())==pal4::GameInfoWindow::kHelpEventKey&&std::get<2>(events.back())==13,"overlay original Help event");
    click(pal4::portable::SystemOverlayPanel::frame,0,true);Check(events.size()==1,"overlay cancelled Close");click(pal4::portable::SystemOverlayPanel::frame,0);Check(feedback_order==original_feedback[1],"Close actual original default feedback order");feedback_order.clear();
    Check(events.size()==2&&std::get<0>(events.back())==pal4::FrameToolbar::kCloseEventKey,"overlay original Close event");
    click(pal4::portable::SystemOverlayPanel::toolbar,6);Check(buttons.empty(),"disabled overlay toolbar clicked");Check(feedback_order==original_feedback[3],"disabled toolbar actual original denial");feedback_order.clear();click(pal4::portable::SystemOverlayPanel::toolbar,2);
    Check(buttons==std::vector<unsigned>{2},"overlay toolbar semantic command");Check(feedback_order==original_feedback[2],"toolbar actual original callback/default feedback");feedback_order.clear();
    const auto point=unsigned((300<<16)|400);Check(!presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONDOWN,MK_LBUTTON,point)&&!presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONUP,0,point),"overlay transparent canvas intercepted page input");
    view.PointerMove(400,300);hide();for(bool opened:view.Snapshot().document_open)Check(!opened,"overlay closed document retained");show();
    Check(draw("reopened.rgba")==baseline,"overlay reopen did not restore state/pixels");
    Check(!ui.SystemToolbarRootAddress()&&ui.SystemToolbarIdentity()&&pal4::rmlui::test::ToolbarLegacyLayoutAbsent(ui),"toolbar source DLL layout must be absent");
    {
        struct ToolbarGame final:pal4::ISystemToolbarGameRuntime {
            pal4::NativeCeguiUiSession& ui;std::array<unsigned,140> manager{},image{};std::uint8_t forge{};unsigned returns{},controller{},index_at_show{};std::vector<std::tuple<unsigned,unsigned,unsigned>> calls;FeedbackLog* feedback{};
            explicit ToolbarGame(pal4::NativeCeguiUiSession& u):ui(u){}
            unsigned FrameManager()override{return reinterpret_cast<unsigned>(manager.data());}
            void DispatchEvent(unsigned tree,unsigned key,unsigned a,unsigned b)override{Check(tree==FrameManager()+260,"toolbar source event tree");calls.emplace_back(key,a,b);if(a==1&&feedback)feedback->emplace_back("toolbar");if(a==1&&controller)index_at_show=*reinterpret_cast<const unsigned*>(controller+60u);}
            unsigned SmithSystem()override{return reinterpret_cast<unsigned>(&forge);}
            void SetVisible(unsigned,unsigned v,unsigned p)override{Check(ui.BindSystemToolbarParent(v!=0,p),"toolbar visibility fixture");}
            unsigned Game()override{return reinterpret_cast<unsigned>(image.data());}
            int SceneMode(unsigned)override{throw std::logic_error("unused fixture scene");}
            unsigned TradeSystem()override{throw std::logic_error("unused fixture trade");}
            std::uint8_t ClearTradeItemInfo(unsigned)override{throw std::logic_error("unused fixture trade close");}
            std::uint8_t InitializeGameState(unsigned g,unsigned mode,unsigned argument)override{Check(g==Game()&&mode==1&&!argument,"toolbar original return arguments");++returns;return 1;}
        } game(ui);game.feedback=&feedback_order;
        pal4::NativeSystemToolbarActions* current{};unsigned notifications{};
        pal4::NativeEventHandlerArray active([&](unsigned member,unsigned slot){Check(current&&member==current->ActiveComponentAddress(),"component real hover owner");if(slot==20u)++notifications;return current->DispatchActiveCallback(member,slot);},[&](unsigned member,unsigned slot,unsigned event){Check(current!=nullptr,"component keyboard owner");return current->DispatchActivePredicate(member,slot,event);});
        pal4::NativeSystemToolbarActions actions(nullptr,ui,game,&active);current=&actions;game.controller=actions.FrameAddress();(void)active.Insert(actions.ActiveComponentAddress());
        const auto navigation=[&]{return *reinterpret_cast<const unsigned*>(actions.FrameAddress()+60u);};unsigned index_at_feedback{};observe_feedback=[&]{index_at_feedback=navigation();};
        Check(ui.BindSystemToolbarClickHandler([&](unsigned event){return actions.OnButtonClick(event);}),"toolbar ordinary click binding");
        constexpr std::array<unsigned,7> keys{0x8a80bc,0x8a81d0,0x8b00d4,0x8a8098,0x8a8548,0x8b06a8,0x8b0f1c};
        const auto check_action=[&](unsigned index){Check(game.calls.size()==8,"toolbar seven hides and synchronous show");for(unsigned j=0;j<7;++j)Check(game.calls[j]==std::tuple{keys[j],0u,0u},"toolbar original clear order");Check(game.calls.back()==std::tuple{keys[index],1u,0u},"toolbar original command and canvas context");const auto state=view.Snapshot();for(unsigned j=0;j<7;++j)Check(state.selected[j]==(j==index),"toolbar original selection");Check(game.forge==(index==6),"toolbar original Smith flag");constexpr std::array<unsigned,7> indices{1,3,0,2,5,6,4};Check(navigation()==indices[index],"release tracks source navigation order");Check(index_at_feedback==game.index_at_show,"feedback precedes raw release tracking");};
        for(unsigned i=0;i<7;++i)view.SetToolbarEnabled(i,true);
        for(unsigned i=0;i<7;++i){feedback_order.clear();game.calls.clear();game.forge=0;click(pal4::portable::SystemOverlayPanel::toolbar,i);check_action(i);Check(feedback_order==original_feedback[2],"seven toolbar buttons retain original feedback");}
        constexpr std::array<unsigned,7> shortcuts{2,0,3,1,6,4,5};
        for(unsigned i=0;i<7;++i){feedback_order.clear();const auto prior_notifications=notifications;game.calls.clear();game.forge=0;std::array<unsigned,5> event{};event[4]=59+i;Check(actions.HandleKeyInput(reinterpret_cast<unsigned>(event.data())),"source toolbar shortcut");check_action(shortcuts[i]);Check(feedback_order==original_feedback[2]&&notifications==prior_notifications,"seven shortcuts feedback without added hover");}
        view.SetToolbarEnabled(6,false);game.calls.clear();const auto feedback_before_disabled=feedback_order.size();std::array<unsigned,5> event{};event[4]=63;Check(actions.HandleKeyInput(reinterpret_cast<unsigned>(event.data()))&&game.calls.empty()&&feedback_order.size()==feedback_before_disabled,"disabled source shortcut must not activate or play");
        // MouseMove notifies the actual array but never changes the index.
        const auto box=view.Rectangle(pal4::portable::SystemOverlayPanel::toolbar,3);const auto point_equipment=unsigned((int(box[1]+box[3]/2)<<16)|int(box[0]+box[2]/2));
        const auto old_index=navigation(),old_notifications=notifications;game.calls.clear();
        (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_MOUSEMOVE,0,point_equipment);
        Check(navigation()==old_index&&notifications>old_notifications&&game.calls.empty(),"source hover notifies live array without tracking or action");
        click(pal4::portable::SystemOverlayPanel::toolbar,3,true);
        Check(navigation()==2&&game.calls.empty(),"cancelled release tracks source Equipment without action");
        event[4]=205;Check(active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()))==1&&game.calls.empty()&&view.Snapshot().highlighted[1],"cancel then source Right navigation");
        event[4]=28;Check(active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()))==1,"cancel then source Enter");check_action(1);
        // Captured release tracks only after the synchronous original action.
        const auto before_click=navigation();game.calls.clear();click(pal4::portable::SystemOverlayPanel::toolbar,2);check_action(2);
        Check(game.index_at_show==before_click&&navigation()==0,"source Clicked precedes release tracking");
        // Retained ordinary metadata still skips disabled buttons.
        view.SetToolbarEnabled(0,false);event[4]=205;game.calls.clear();
        Check(active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()))==1&&view.Snapshot().highlighted[3],"source navigation skips disabled Property");
        event[4]=28;Check(active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()))==1,"source Enter after disabled skip");check_action(3);
        // Losing focus/capture discards the held release; it must not move the
        // source index or activate a different page after ownership changes.
        const auto role_box=view.Rectangle(pal4::portable::SystemOverlayPanel::toolbar,2);
        const auto role_point=unsigned((int(role_box[1]+role_box[3]/2)<<16)|int(role_box[0]+role_box[2]/2));
        for(const auto cancel:{WM_KILLFOCUS,WM_CAPTURECHANGED}){
            game.calls.clear();const auto prior=navigation();
            (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_MOUSEMOVE,0,role_point);
            (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONDOWN,MK_LBUTTON,role_point);
            (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),cancel,0,0);
            (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONUP,0,role_point);
            Check(navigation()==prior&&game.calls.empty(),"focus or external capture loss leaked source release");
        }
        unsigned replacement_releases{};
        view.PointerMove(role_box[0]+role_box[2]/2,role_box[1]+role_box[3]/2);view.PointerDown();
        view.BindToolbarPointer([&](const pal4::portable::ToolbarPointerEvent& e){if(e.kind==pal4::portable::ToolbarPointerEvent::Kind::release)++replacement_releases;});
        view.PointerUp();Check(!replacement_releases&&game.calls.empty(),"old toolbar release reached replacement owner");
        Check(actions.Close()==1&&game.returns==1&&!view.Snapshot().presented[3],"ordinary toolbar original Scene return");
        game.calls.clear();event[4]=59;Check(actions.HandleKeyInput(reinterpret_cast<unsigned>(event.data()))&&game.calls.empty(),"hidden toolbar shortcut must not activate");
        view.BindToolbarPointer({});ui.ClearSystemToolbarClickHandler();(void)active.Remove(actions.ActiveComponentAddress());active.ReleaseStorage();Check(!active.OutstandingAllocations(),"toolbar activity storage released");current=nullptr;observe_feedback={};
    }
    view.SetPresented(pal4::portable::SystemOverlayPanel::toolbar,true);view.SetToolbarEnabled(0,true);feedback_order.clear();
    view.BindToolbar([&](unsigned){feedback_order.emplace_back("throw");throw std::runtime_error("expected toolbar callback failure");});
    view.BindToolbarPointer([&](const auto& e){feedback_order.emplace_back(e.kind==pal4::portable::ToolbarPointerEvent::Kind::release?"release":"move");});
    bool threw{};try{view.ActivateToolbar(0);}catch(const std::runtime_error&){threw=true;}Check(threw&&feedback_order==FeedbackLog{"throw","feedback:wa01.wav","release"},"callback exception retains default feedback and release before propagation");
    feedback_order.clear();view.BindToolbar([&](unsigned){feedback_order.emplace_back("replace");view.BindToolbarPointer([&](const auto&){feedback_order.emplace_back("new-owner");});});view.ActivateToolbar(0);
    Check(feedback_order==FeedbackLog{"replace","feedback:wa01.wav"},"shortcut callback replacement cancels stale raw release");view.BindToolbar({});view.BindToolbarPointer({});feedback_order.clear();
    show();
    // Replacing the owning controller during a held press must not deliver the
    // old release to the next owner, even after its documents reopen.
    const auto box=view.Rectangle(pal4::portable::SystemOverlayPanel::info);const auto point_help=unsigned((int(box[1]+box[3]/2)<<16)|int(box[0]+box[2]/2));
    (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_MOUSEMOVE,0,point_help);
    (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONDOWN,MK_LBUTTON,point_help);
    const auto before=events.size();decorations->Close();decorations.reset();decorations=create_decorations();show();
    (void)presentation->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONUP,0,point_help);
    Check(events.size()==before,"old decoration gesture reached recreated owner");
    click(pal4::portable::SystemOverlayPanel::info,0);Check(events.size()==before+1&&std::get<0>(events.back())==pal4::GameInfoWindow::kHelpEventKey,"recreated decoration callback");
    Check(pal4::rmlui::test::DecorationLegacyLayoutsAbsent(ui),"recreated owner created old source controls");
    hide();decorations->Close();Check(!decorations->ToolbarFrame()&&!decorations->InfoFrame(),"retired decoration frames");decorations.reset();view.BindToolbar({});ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"overlay normal shutdown resources");
    std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","scope":"native system overlay component","source_hover_activity":true,"source_pointer_release_order":true,"cancel_release_keyboard":true,"toolbar_legacy_layout_absent":true,"seven_original_toolbar_callbacks":true,"seven_source_shortcuts":true,"source_navigation_skip_disabled":true,"hidden_shortcut_preserved":true,"disabled_shortcut_preserved":true,"legacy_layouts_absent":true,"owner_replacement_cancels_gesture":true,"original_money_clock_services":true,"help_close_original_events":true,"toolbar_semantic_click":true,"disabled_and_cancel_preserved":true,"canvas_input_passes_through":true,"reopen_pixel_restoration":true,"normal_ui_stop":true,"feedback_before_raw_release":true,"callback_error_release":true,"replacement_release_suppressed":true,"help_precise_source_masks":true,"help_precise_pointer_targets":true,"help_transparent_gestures":true,"help_native_capture_filter":true,"base_canvas_overlay_access":true,"help_mask_release_reload":true,"cancel_preserves_document_order":true,"actual_original_feedback":true,"shortcut_feedback_no_hover":true,"actual_gameplay_actions":false,"all_ui_migrated":false})";Check(bool(report),"overlay receipt");
}
}
int main(int argc,char** argv)try{Check(argc==4,"usage: system-overlay-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native system overlay component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
