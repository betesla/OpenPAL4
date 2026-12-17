#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_scene_hud_stats.h"
#include "ui/game/native_control_page_binding.h"
#include "ports/windows_rw/ui/native_cegui_widget_images.h"
#include "core/characters/pal_actor_control.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include <cstring>
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/game/control_page_view.h"
#include "native_minimap_display_probe.h"
#include "native_hud_source_retirement_probe.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#include <rtfsyst.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
struct Stats final:pal4::IMinimapSceneUiStatsDataRuntime {
    int hp{},mp{},mode{};
    unsigned PlayerManager()override{return reinterpret_cast<unsigned>(this);}
    unsigned ReadWord(unsigned p)override{Check(p==PlayerManager()+0x2c50,"HUD fixture selected player identity");return 0;}
    int PlayerStat(unsigned p,unsigned index)override{Check(p==PlayerManager()+0x654&&(index==7||index==8),"HUD fixture stat identity");return index==7?hp:mp;}
    int PlayerMaxStat(unsigned p,unsigned index)override{Check(p==PlayerManager()+0x654&&index==0,"HUD fixture maximum identity");return 100;}
    int PlayerMode(unsigned p)override{Check(p==PlayerManager()+0x654,"HUD fixture mode identity");return mode;}
};
struct State{unsigned hp{},mp{};std::array<std::byte,16> tint{};bool flash{};};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;Check(!std::filesystem::exists(out),"new HUD evidence required");std::filesystem::create_directories(out);
    pal4::test::NativeExceptionTrace trace;
    std::cerr<<"HUD checkpoint: frame start"<<std::endl;
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden HUD frame");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"HUD client size");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"HUD filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"HUD original resources");
    std::cerr<<"HUD checkpoint: resources loaded"<<std::endl;
    pal4::rmlui::test::HudSourceOracle source_oracle;Stats source_stats;source_stats.hp=source_stats.mp=100;
    {
    Check(ui.LoadImageset(root,R"(gamedata\ui\imagesets\gy_0.imageset)"),"HUD jump sequence imageset");
    const auto dll=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");
    const auto sequences=Export<void* (__cdecl*)()>(look,"?getSingletonPtr@OLSequenceImageManager@CEGUI@@SAPAV12@XZ")();
    {pal4::detail::NativeString file(dll,R"(gamedata\ui\sequence_images\tiaoyuetishi.seqimage)"),group(dll,"");Check(Export<void* (__thiscall*)(void*,const void*,const void*)>(look,"?createOLSequenceImage@OLSequenceImageManager@CEGUI@@QAEPAVOLSequenceImage@2@ABVString@2@0@Z")(sequences,file.Data(),group.Data())!=nullptr,"HUD original jump sequence");}
    std::cerr<<"HUD checkpoint: sequence loaded"<<std::endl;
    if(!ui.LoadOriginalMinimapLayout(root)||!ui.LoadOriginalSceneHudLayout())throw std::runtime_error(ui.LastError());
    source_oracle=pal4::rmlui::test::OriginalHudGeometry(ui);
    std::cerr<<"HUD checkpoint: layouts loaded"<<std::endl;
    const auto controls=ui.SceneHudStatsWindows();const auto run=ui.SceneHudRunButtonAddress();std::vector<std::string> original_order;
    {struct Binder{std::shared_ptr<std::vector<std::string>> trace;std::string event;Binder(std::shared_ptr<std::vector<std::string>> t,std::string e):trace(std::move(t)),event(std::move(e)){}virtual bool OnEvent(const void*)const{trace->push_back(event);return false;}virtual ~Binder()=default;};
        const auto trace=std::make_shared<std::vector<std::string>>();for(const auto& [symbol,name]:std::array<std::pair<const char*,const char*>,3>{{{"?EventMouseButtonDown@Window@CEGUI@@2VString@2@B","press"},{"?EventMouseButtonUp@Window@CEGUI@@2VString@2@B","release"},{"?EventClicked@PushButton@CEGUI@@2VString@2@B","activate"}}}){void* connection{};auto* binder=new Binder(trace,name);reinterpret_cast<void* (__thiscall*)(void*,void**,const void*,void*)>((*reinterpret_cast<void***>(run))[2])(reinterpret_cast<void*>(run),&connection,Export<const void*>(dll,symbol),binder);Check(connection!=nullptr,"HUD source event subscription");Export<void (__thiscall*)(const void*)>(dll,"?release@Referenced@CEGUI@@QBEXXZ")(connection);}
        Check(ui.ActivateSceneHudLocalWindows(),"HUD source event visibility");(void)pal4::NativeCeguiWindowPointerEvents(dll).HandleMouseAtCenter(run);std::ofstream order(out/"hud-original-pointer-order.json");order<<'[';for(unsigned i=0;i<trace->size();++i){if(i)order<<',';order<<'"'<<trace->at(i)<<'"';}order<<']';Check(bool(order),"HUD source event order");original_order=*trace;Check(original_order==std::vector<std::string>{"press","activate","release"},"original HUD synchronous event order");Check(ui.BindSceneHudParents(false),"retire source HUD event probe");}

    const auto image=Export<const void* (__thiscall*)(const void*)>(dll,"?getImage@StaticImage@CEGUI@@QBEPBVImage@2@XZ");
    std::vector<State> reference;Stats data;bool flash{};
    for(int mode:{0,1,2})for(int hp=0;hp<=100;hp+=10)for(int mp=0;mp<=100;mp+=10){data.mode=mode;data.hp=hp;data.mp=mp;
        pal4::UpdateNativeSceneHudStats(dll,controls,data,flash);State state;state.hp=reinterpret_cast<unsigned>(image(reinterpret_cast<void*>(controls[0])));state.mp=reinterpret_cast<unsigned>(image(reinterpret_cast<void*>(controls[1])));std::memcpy(state.tint.data(),reinterpret_cast<const void*>(controls[2]+0x830),16);state.flash=flash;reference.push_back(state);}
    pal4::NativeCeguiWidgetImages original(dll);std::array<std::array<unsigned,4>,3> movement{};pal4::PalActorControlState control;
    constexpr pal4::MinimapButtonImageState states[]{pal4::MinimapButtonImageState::Normal,pal4::MinimapButtonImageState::Highlight,pal4::MinimapButtonImageState::Disabled,pal4::MinimapButtonImageState::Pushed};
    for(unsigned mode=0;mode<3;++mode){control.words[33]=mode;Check(ui.UpdateSceneHudMovement(control),"HUD original movement update");for(unsigned n=0;n<4;++n)movement[mode][n]=original.ButtonImage(run,"Self",states[n]);}
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("HUD leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
    auto view=ui.UiPresentation()->CreateSceneHud();auto binding=std::make_shared<pal4::NativeControlPageBinding>("portrait/",view,[&](auto member){return ui.ReadUiResource(member);});
    Check(view->Snapshot().controls.at("StaticTimer").bitmap_font=="fonts/RoleHpDec.font",
        "portrait countdown uses its original bitmap digit font");
    binding->RegisterWindow(controls[0],"ImgHpMask");binding->RegisterWindow(controls[1],"ImgRageMask");binding->RegisterWindow(controls[2],"BtnSystem");binding->RegisterWindow(run,"BtnRun");
    pal4::portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});std::map<unsigned,std::string> uris;
    const auto remember=[&](const std::string& name){uris[original.Image("zhujiemian0",name)]=pal4::rmlui::OriginalImageUri(pal4::portable::ResolveTutorialImage(source,"zhujiemian0",name));};
    for(unsigned n=0;n<10;++n){remember("hp"+std::to_string(n));remember("mp"+std::to_string(n));}for(const char* name:{"zou","zou2","zou3","pao","pao2","pao3","kuaipao","kuaipao2","kuaipao3"})remember(name);
    unsigned cases{},captures{};flash=false;view->SetVisible("ImgJumpHint",false);view->SetPresented(true);
    {const auto box=view->Rectangle("Root");const auto width=Export<float (__thiscall*)(const void*,unsigned)>(dll,"?getWidth@Window@CEGUI@@QBEMW4MetricsMode@2@@Z")(reinterpret_cast<const void*>(ui.SceneHudRootAddress()),1);const auto height=Export<float (__thiscall*)(const void*,unsigned)>(dll,"?getHeight@Window@CEGUI@@QBEMW4MetricsMode@2@@Z")(reinterpret_cast<const void*>(ui.SceneHudRootAddress()),1);Check(std::abs(width-box[2])<.025f&&std::abs(height-box[3])<.025f,"HUD source Root maximum size");view->SetSize("Root",{804,604});const auto resized=view->Rectangle("Root");Check(std::abs(resized[2]-width)<.025f&&std::abs(resized[3]-height)<.025f,"HUD source maximum survives explicit size update");std::ofstream geometry(out/"hud-root-geometry.json");geometry<<"{\"legacy_absolute_size\":["<<width<<','<<height<<"],\"converted_design_size\":["<<box[2]<<','<<box[3]<<"],\"source_root_maximum_verified\":true,\"full_geometry_equivalence\":false}";Check(bool(geometry),"HUD root source constraint diagnostic");}

    for(int mode:{0,1,2})for(int hp=0;hp<=100;hp+=10)for(int mp=0;mp<=100;mp+=10){data.mode=mode;data.hp=hp;data.mp=mp;
        pal4::UpdateNativeSceneHudStats(dll,controls,data,flash,binding);const auto snapshot=view->Snapshot();const auto& expected=reference.at(cases++);Check(snapshot.controls.at("ImgHpMask").image==uris.at(expected.hp)&&snapshot.controls.at("ImgRageMask").image==uris.at(expected.mp),"HUD original hp/rage source images");Check(flash==expected.flash,"HUD original blink timing/state");
        const auto colour=snapshot.controls.contains("BtnSystem")?snapshot.controls.at("BtnSystem").image_colour.value_or(std::array<float,4>{1,1,1,1}):std::array<float,4>{1,1,1,1};alignas(4)std::array<std::byte,24> native{};
        Export<void (__thiscall*)(void*,float,float,float,float)>(dll,"??0colour@CEGUI@@QAE@MMMM@Z")(native.data(),colour[0],colour[1],colour[2],colour[3]);Check(std::memcmp(native.data(),expected.tint.data(),16)==0,"HUD original tint values through public colour constructor");}
    const auto draw=[&](const char* name){Check(frame.Begin()&&ui.Render(),"HUD actual rendering");const auto pixels=frame.ReadPixels();std::ofstream f(out/(std::string(name)+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f)&&pixels.size()==800*600*4,"HUD framebuffer");++captures;return pixels;};
    for(unsigned mode=0;mode<3;++mode){control.words[33]=mode;Check(ui.UpdateSceneHudMovement(control,binding),"HUD modern movement update");const auto skin=view->Snapshot().controls.at("BtnRun").button_image_overrides;for(unsigned n=0;n<4;++n)Check(skin[n]==uris.at(movement[mode][n]),"HUD original four-state movement skin");}
    {pal4::NativeCeguiWidgetImages modern(dll,binding);const auto prior=view->Snapshot().controls.at("BtnRun").button_image_overrides;const auto replacement=modern.Image("zhujiemian0","pao2");modern.SetButtonImage(run,"Self",pal4::MinimapButtonImageState::Highlight,replacement);const auto skin=view->Snapshot().controls.at("BtnRun").button_image_overrides;
        for(unsigned n:{0u,2u,3u})Check(skin[n]==prior[n],"single HUD button state overwrote another source state");Check(skin[1]==uris.at(replacement)&&modern.ButtonImage(run,"Self",pal4::MinimapButtonImageState::Highlight)==replacement,"modern button image identity getter");Check(original.ButtonImage(run,"Self",pal4::MinimapButtonImageState::Highlight)!=replacement,"modern HUD state must not be read from old DLL widget");Check(ui.UpdateSceneHudMovement(control,binding),"restore actual HUD movement skin");}
    pal4::rmlui::test::ProbeMinimapDisplay(ui,dll,binding,out,[&]{Check(frame.Begin()&&ui.Render(),"minimap actual rendering");return frame.ReadPixels();});++captures;
    Check(ui.UpdateSceneHudMovement(control,binding),"restore HUD after minimap routing probe");
    unsigned gesture_cases{};
    {
        using Gesture=pal4::portable::ControlGestureEvent;using Pointer=pal4::portable::ControlPointerEvent;
        std::vector<std::string> events;bool close_on_activate{},close_on_press{},throw_on_press{},throw_on_activate{};
        view->BindGestureInput([&](const auto& event){Check(event.control=="BtnRun","HUD scalar gesture identity");events.push_back(event.phase==Gesture::Phase::press?"press":event.phase==Gesture::Phase::release?"release":"cancel");if(close_on_press&&event.phase==Gesture::Phase::press)view->SetPresented(false);if(throw_on_press&&event.phase==Gesture::Phase::press)throw std::runtime_error("expected press failure");});
        view->BindInput([&](const auto& event){if(event.kind!=Pointer::Kind::activate)return;Check(event.control=="BtnRun","HUD pointer action identity");events.push_back("activate");if(close_on_activate)view->SetPresented(false);if(throw_on_activate)throw std::runtime_error("expected activation failure");});
        const auto r=view->Rectangle("BtnRun");float x{},y{};bool found{};
        for(float py=r[1]+1;py<r[1]+r[3]&&!found;py+=2)for(float px=r[0]+1;px<r[0]+r[2];px+=2)if(view->HitControl(px,py)=="BtnRun"){x=px;y=py;found=true;break;}
        Check(found,"HUD source button actionable hit");
        const auto down=[&]{events.clear();view->PointerMove(x,y);view->PointerDown();};
        const auto expect=[&](const std::vector<std::string>& wanted){Check(events==wanted,"HUD scalar capture event order");++gesture_cases;};
        down();view->PointerUp();expect(original_order);
        down();view->PointerMove(-20,-20);view->PointerUp();expect({"press","release"});
        down();view->PointerCancel();view->PointerUp();expect({"press","cancel"});
        down();view->SetEnabled("BtnRun",false);view->PointerUp();expect({"press","cancel"});
        events.clear();view->PointerMove(x,y);view->PointerDown();view->PointerUp();expect({});view->SetEnabled("BtnRun",true);
        down();view->SetVisible("Root",false);view->PointerUp();expect({"press","cancel"});view->SetVisible("Root",true);
        down();view->SetPresented(false);view->PointerUp();expect({"press","cancel"});view->SetPresented(true);
        down();view->SetEnabled("Root",false);view->PointerUp();expect({"press","cancel"});
        events.clear();view->PointerMove(x,y);view->PointerDown();view->PointerUp();expect({});view->SetEnabled("Root",true);
        down();view->ReparentControl("BtnRun","zoupaoanniudi");view->PointerUp();expect({"press","cancel"});
        close_on_press=true;down();view->PointerUp();expect({"press","cancel"});close_on_press=false;view->SetPresented(true);
        close_on_activate=true;down();view->PointerUp();expect(original_order);close_on_activate=false;view->SetPresented(true);
        throw_on_press=true;try{down();Check(false,"press failure was swallowed");}catch(const std::runtime_error& e){Check(std::string(e.what())=="expected press failure","unexpected press failure");}throw_on_press=false;view->PointerUp();expect({"press","cancel"});
        throw_on_activate=true;down();try{view->PointerUp();Check(false,"activation failure was swallowed");}catch(const std::runtime_error& e){Check(std::string(e.what())=="expected activation failure","unexpected activation failure");}throw_on_activate=false;expect(original_order);
        down();view->BindGestureInput({});view->PointerUp();expect({"press","cancel"});
        unsigned stale_release{};
        view->BindGestureInput([&](const auto& event){events.push_back(event.phase==Gesture::Phase::press?"press":"unexpected");});
        view->BindInput([&](const auto& event){if(event.kind!=Pointer::Kind::activate)return;events.push_back("activate");view->BindGestureInput([&](const auto&){++stale_release;});});
        down();view->PointerUp();expect({"press","activate"});Check(stale_release==0,"release leaked to replacement gesture owner");view->BindGestureInput({});view->BindInput({});
    }
    const auto before=draw("hud-stats-movement");const auto saved=view->Snapshot();view->SetPresented(false);Check(!view->Snapshot().document_open,"HUD display releases document");view->SetPresented(true);Check(draw("hud-reopened")==before,"HUD display state restores identical pixels");
    Check(view->Snapshot().controls.at("BtnRun").button_image_overrides==saved.controls.at("BtnRun").button_image_overrides,"HUD per-state skin survives reopen");binding.reset();
    {
        const auto weak=std::weak_ptr(view);std::vector<std::string> events;
        view->BindGestureInput([&](const auto& event){using Phase=pal4::portable::ControlGestureEvent::Phase;events.push_back(event.phase==Phase::press?"press":event.phase==Phase::release?"release":"cancel");});
        view->BindInput([&](const auto& event){if(event.kind==pal4::portable::ControlPointerEvent::Kind::activate){events.push_back("activate");view.reset();}});
        const auto r=view->Rectangle("BtnRun");bool hit{};for(float y=r[1]+1;y<r[1]+r[3]&&!hit;y+=2)for(float x=r[0]+1;x<r[0]+r[2];x+=2)if(view->HitControl(x,y)=="BtnRun"){view->PointerMove(x,y);hit=true;break;}
        Check(hit,"HUD lifetime test source hit");auto* borrowed=view.get();borrowed->PointerDown();borrowed->PointerUp();
        Check(!view&&weak.expired()&&events==original_order,"HUD activation releases final view owner safely after synchronous release");++gesture_cases;
    }
    std::ofstream report(out/"receipt.json");report<<"{\"scalar_gesture_cases\":"<<gesture_cases<<",\"status\":\"passed\",\"scope\":\"original HUD stats and movement through explicit value view adapter\",\"stat_states\":"<<cases<<",\"movement_modes\":3,\"captures\":"<<captures<<",\"original_image_identity\":true,\"original_blink_state\":true,\"original_tint_values\":true,\"partial_button_skin\":true,\"source_root_maximum\":true,\"close_reopen_pixels\":true,\"game_hud_enabled\":false,\"hud_pointer_actions\":false,\"minimap_migrated\":false}";Check(bool(report),"HUD display receipt");
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"HUD UI resource retirement");
    pal4::rmlui::test::ProbeHudSourceRetirement(root,assets,out,frame,source_stats,source_oracle);
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: hud-display GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("HUD component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
