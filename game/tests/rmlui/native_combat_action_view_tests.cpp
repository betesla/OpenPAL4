#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/combat/native_combat_action_window.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/game/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#include "native_source_layout_absence.h"
#include <rtfsyst.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
constexpr const char* Names[]{"BtnAttack","BtnDefend","BtnStunt","BtnMagic","BtnArticle","BtnFlee"};
struct Values{std::array<bool,6> enabled{};unsigned selected{};};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
 using pal4::detail::Export;Check(!std::filesystem::exists(out),"new action evidence");std::filesystem::create_directories(out);
 pal4::test::NativeExceptionTrace trace;pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden action frame");
 RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"action client");
 struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"action filesystem");
 pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"action original resources");
 {
 Check(ui.EnsureOriginalSystemBoldFont(),"original combat base fonts");
 pal4::NativeCombatActionWindow* current{};
 pal4::NativeEventHandlerArray active([&](auto a,auto s){return current->InvokeVirtual(a,s);},[&](auto a,auto s,auto e){return current->InvokePredicate(a,s,e);});
 const auto dll=GetModuleHandleW(L"CEGUIBase.dll");const auto disabled=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isDisabled@Window@CEGUI@@QBE_N_N@Z");
 const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
 std::array<std::vector<unsigned>,6> release_order;
 std::vector<unsigned> original_events;
 std::array<std::array<float,4>,6> rectangles{};std::vector<Values> reference;unsigned mask{};bool magic{};
 {
  pal4::NativeCombatActionWindow page(ui,root,active);current=&page;
  Check(!ui.RetireCombatActionLayout(),"live Action owner protected");
  page.BindAvailability([&](auto,unsigned i){return (mask>>i)&1u;},[&]{return magic;});
  page.BindHandler([&](unsigned method,unsigned){if(method==0x4af770u||method==0x541480u)original_events.push_back(method);return true;});
  Check(ui.SetCombatLayoutVisible(pal4::NativeCombatLayout::Action,true),"original action parent");
  for(mask=0;mask<64;++mask)for(unsigned m=0;m<2;++m){magic=m!=0;page.SetVisible(1,true);Values state;state.selected=page.Word(60);
   for(unsigned n=0;n<6;++n)state.enabled[n]=!disabled(reinterpret_cast<void*>(page.Button(n)),false);reference.push_back(state);
   page.SetVisible(0,false);
  }
  mask=63;magic=true;page.SetVisible(1,true);
  for(unsigned n=0;n<6;++n){const auto w=page.Button(n);const auto r=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);rectangles[n]={r.x,r.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};}
  for(unsigned n=0;n<6;++n){original_events.clear();(void)pal4::NativeCeguiWindowPointerEvents(dll).HandleMouseAtCenter(page.Button(n));page.RethrowEventError();release_order[n]=original_events;Check(original_events.size()==2,"original action release/click subscriptions");}
  page.Close();current=nullptr;
 }
 Check(ui.RetireCombatActionLayout(),"retire closed Action oracle");
 ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("action input leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
 unsigned cases{},clicks{};std::vector<unsigned> events;std::array<std::array<float,2>,6> points{};
 {
  pal4::NativeCombatActionWindow page(ui,root,active);current=&page;auto view=ui.UiPresentation()->CombatAction();Check(bool(view),"production action factory");
  Check(!ui.RetireCombatActionLayout(),"live Action owner protected");
  page.BindAvailability([&](auto,unsigned i){return (mask>>i)&1u;},[&]{return magic;});
  page.BindHandler([&](unsigned method,unsigned event){events.push_back(method);if(method==0x541480u){const auto w=*reinterpret_cast<const unsigned*>(event+8);bool found{};for(unsigned n=0;n<6;++n)if(page.Button(n)==w){++clicks;found=true;}Check(found,"action callback identity");}return true;});
  for(mask=0;mask<64;++mask)for(unsigned m=0;m<2;++m){magic=m!=0;view->SetPresented(true);page.SetVisible(1,true);const auto& source=reference.at(cases++);
   for(unsigned n=0;n<6;++n)Check(view->IsEnabled(Names[n])==source.enabled[n],"original actor availability/magic gate");
   Check(page.Word(60)==source.selected,"original first enabled navigation");
   page.SetVisible(0,false);view->SetPresented(false);Check(!active.Size(),"hidden action input removal");
  }
  mask=63;magic=true;view->SetPresented(true);page.SetVisible(1,true);
  Check(!ui.CombatLayoutRoot(pal4::NativeCombatLayout::Action)&&pal4::rmlui::test::SourceLayoutAbsent(ui,"CombatActionConsoleWindow")&&!page.SubscriptionCount()&&page.PresentationSubscriptionCount()==18u,"modern action must not use DLL display/input");
  for(unsigned n=0;n<6;++n){const auto r=view->Rectangle(Names[n]);for(unsigned j=0;j<4;++j)Check(std::abs(r[j]-rectangles[n][j])<.025f,"original action geometry");
   float x{},y{};bool found{};for(float py=r[1]+1;py<r[1]+r[3]&&!found;py+=2)for(float px=r[0]+1;px<r[0]+r[2];px+=2)if(view->HitControl(px,py)==Names[n]){found=true;x=px;y=py;break;}Check(found,"action source hit");
   points[n]={x,y};
   const auto pos=MAKELPARAM(int(x),int(y));events.clear();const auto before=clicks;
   for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})Check(ui.ProcessMouseMessage(frame.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,pos),"action ordinary pointer");
   std::cerr<<"action "<<n<<" original release:";for(auto method:release_order[n])std::cerr<<std::hex<<method<<",";std::cerr<<" modern:";for(auto method:events)std::cerr<<std::hex<<method<<",";std::cerr<<std::dec<<"\n";
   std::vector<unsigned> order;for(auto method:events)if(method==0x4af770u||method==0x541480u)order.push_back(method);Check(clicks==before+1&&order==release_order[n],"action synchronous original navigation/click order");
   (void)ui.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,MK_LBUTTON,pos);(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);(void)ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,pos);Check(clicks==before+1,"action pointer cancel");
  }
  const auto closing_point=MAKELPARAM(int(points[0][0]),int(points[0][1]));
  Check(ui.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,MK_LBUTTON,closing_point),"action capture before hide");
  view->SetPresented(false);const auto prior_clicks=clicks;
  Check(ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,closing_point)&&clicks==prior_clicks,"closed Action swallows pending release without legacy/world leak");
  view->SetPresented(true);page.SetVisible(1,true);
  events.clear();page.BindHandler([&](unsigned method,unsigned){events.push_back(method);if(method==0x541480u)page.Close();return true;});
  const auto point=MAKELPARAM(int(points[0][0]),int(points[0][1]));
  for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})(void)ui.ProcessMouseMessage(frame.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point);
  bool rejected{};try{page.RethrowEventError();}catch(const std::logic_error&){rejected=true;}
  Check(rejected&&!events.empty()&&events.back()==0x4af770u&&view->Presented(),"callback close rejected; release completes before retained error");
  Check(frame.Begin()&&ui.Render(),"actual action rendering");const auto pixels=frame.ReadPixels();std::ofstream f(out/"action.rgba",std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f)&&pixels.size()==800*600*4,"action framebuffer");
  page.Close();Check(!view->Snapshot().document_open&&!active.Size(),"action retirement");view->PointerUp();current=nullptr;
 }
 std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"actual Action owner and original DLL display differential; fixture command consumer\",\"legacy_layout_absent\":true,\"source_control_count\":7,\"live_owner_retirement_rejected\":true,\"availability_cases\":"<<cases<<",\"pointer_clicks\":"<<clicks<<",\"actual_combat_commands\":false,\"all_ui_migrated\":false}";
 }
 ui.Stop();
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: action-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Action component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
