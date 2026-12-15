#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/combat/native_combat_main_window.h"
#include "native_source_layout_absence.h"
#include "core/combat/native_combat_sequence.h"
#include "core/combat/native_combat_tooltip_data.h"
#include "core/combat/native_combat_system_image.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/game/control_page_view.h"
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
void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
constexpr const char* Names[]{"StaticRole1","StaticRole2","StaticRole3","StaticMonster1","StaticMonster2","StaticMonster3","StaticMonster4","StaticMonster5","StaticMonster6","guaishuliang","PanelMonsterInfo","EditMonsterInfo"};
struct Values{std::array<std::array<float,4>,12> rect{};std::array<bool,12> visible{};std::string count,text;};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
 using pal4::detail::Export;Check(!std::filesystem::exists(out),"new main evidence");std::filesystem::create_directories(out);
 pal4::test::NativeExceptionTrace trace;pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden main frame");
 RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"main client");
 struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"main filesystem");
 pal4::NativeCeguiUiSession ui;std::cerr<<"main checkpoint: UI start"<<std::endl;
 if(!ui.Start(root,800,600))throw std::runtime_error(ui.LastError());
 std::cerr<<"main checkpoint: original Puzzle font"<<std::endl;
 if(!ui.LoadOriginalPuzzleFont(root))throw std::runtime_error(ui.LastError());
 std::cerr<<"main checkpoint: original widget/main resources"<<std::endl;
 if(!ui.InitializeWidgetRendering(root)||!ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")||!ui.LoadOriginalMainLayout()||!ui.HideMainLayout()||!ui.EnsureOriginalSystemBoldFont())throw std::runtime_error(ui.LastError());

 {
 std::cerr<<"main checkpoint: source fonts"<<std::endl;
 if(!ui.LoadOriginalMinimapLayout(root)||!ui.LoadOriginalScenarioDialogLayout(root))throw std::runtime_error(ui.LastError());
 std::cerr<<"main checkpoint: source fonts ready"<<std::endl;
 const auto dll=GetModuleHandleW(L"CEGUIBase.dll");const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
 const auto text=Export<const void* (__thiscall*)(const void*)>(dll,"?getText@Window@CEGUI@@QBEABVString@2@XZ");const auto cstr=Export<const char* (__thiscall*)(const void*)>(dll,"?c_str@String@CEGUI@@QBEPBDXZ");
 const auto snapshot=[&]{Values v;for(unsigned i=0;i<12;++i){const auto w=ui.CombatLayoutControl(pal4::NativeCombatLayout::Main,Names[i]);const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);v.rect[i]={p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};v.visible[i]=visible(reinterpret_cast<void*>(w),false);}
  v.count=cstr(text(reinterpret_cast<void*>(ui.CombatLayoutControl(pal4::NativeCombatLayout::Main,"guaishuliang"))));v.text=cstr(text(reinterpret_cast<void*>(ui.CombatLayoutControl(pal4::NativeCombatLayout::Main,"EditMonsterInfo"))));return v;};
 std::vector<pal4::NativeCombatSequence> sequences;
 for(unsigned n=0;n<12;++n){pal4::NativeCombatSequence seq;
  for(unsigned i=0;i<3;++i)seq.players.push_back({0x1000u+i*256,i,"101",float((n+i)%5)*.25f,(n+i)%4==0,false,true});
  for(unsigned i=0;i<6;++i){seq.monsters.push_back({0x5000u+i*256,i,"465",float((n+i)%5)*.25f,(n+i)%3==0,false,true});seq.all_monsters.push_back({0x5000u+i*256,i,"465",0,false,(n+i)%2==0,(n+i)%3==0});}sequences.push_back(std::move(seq));}
 pal4::NativeCombatTooltipData tip;tip.actor=0x5000;tip.system=0x9000;tip.camera=0xa000;tip.monster=true;tip.text="Monster";tip.permanent={1,4,28};tip.timed={2};tip.hp=37;tip.maximum_hp=100;tip.actor_ui={400,280};
 std::array<float,4> source_bounds{};std::vector<Values> reference;std::vector<Values> tooltips;Values reference_reopen;
 std::array<std::array<float,2>,95> original_glyphs{};
 const auto fm=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@FontManager@CEGUI@@SAPAV12@XZ")();pal4::detail::NativeString font_name(dll,"dialog_simsun");
 const auto font=Export<void* (__thiscall*)(const void*,const void*)>(dll,"?getFont@FontManager@CEGUI@@QBEPAVFont@2@ABVString@2@@Z")(fm,font_name.Data());
 const auto extent=Export<float (__thiscall*)(const void*,const void*,float)>(dll,"?getTextExtent@Font@CEGUI@@QBEMABVString@2@M@Z");
 for(unsigned i=0;i<original_glyphs.size();++i){pal4::detail::NativeString one(dll,std::string(1,char(i+32))),two(dll,std::string(2,char(i+32)));original_glyphs[i]={extent(font,one.Data(),1.f),extent(font,two.Data(),1.f)};}
 {
  pal4::NativeCombatMainWindow page(ui,root);std::cerr<<"main checkpoint: old constructor"<<std::endl;Check(!ui.RetireCombatMainLayout(),"live original Main owner protected");page.BindParent(true);source_bounds=page.SequenceBounds();
  for(const auto& seq:sequences){page.RefreshSequence(seq,3);
   const auto userdata=Export<void* (__thiscall*)(const void*)>(dll,"?getUserData@Window@CEGUI@@QBEPAXXZ");
   for(const auto& actor:seq.players)if(!actor.state_three){const auto w=ui.CombatLayoutControl(pal4::NativeCombatLayout::Main,Names[actor.slot]);const auto actual=reinterpret_cast<unsigned>(userdata(reinterpret_cast<void*>(w)));if(actual!=1u){std::cerr<<"userdata old="<<actual<<" expected="<<1u<<std::endl;throw std::runtime_error("original icon visibility flag boundary");}}
   reference.push_back(snapshot());}
  std::cerr<<"main checkpoint: old sequences"<<std::endl;
  for(unsigned n=0;n<4;++n){std::cerr<<"main checkpoint: tooltip "<<n<<std::endl;tip.monster=n%2==0;tip.text=n>1?"Monster longer name":"Monster";Check(page.DisplayTooltip(tip,5,{100.f+40*n,120.f}),"old tooltip");tooltips.push_back(snapshot());
   const auto edit=reinterpret_cast<void*>(ui.CombatLayoutControl(pal4::NativeCombatLayout::Main,"EditMonsterInfo"));
   const auto fm=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@FontManager@CEGUI@@SAPAV12@XZ")();pal4::detail::NativeString font_name(dll,"dialog_simsun"),hp(dll,"37/100");
   const auto font=Export<void* (__thiscall*)(const void*,const void*)>(dll,"?getFont@FontManager@CEGUI@@QBEPAVFont@2@ABVString@2@@Z")(fm,font_name.Data());
   std::cerr<<"old tooltip metrics "<<n<<" width="<<Export<float (__thiscall*)(const void*)>(GetModuleHandleW(L"OIRAMLOOK.dll"),"?getMaxLineWidth@OLFormatEditbox@CEGUI@@QBEMXZ")(edit)<<" height="<<Export<float (__thiscall*)(const void*)>(GetModuleHandleW(L"OIRAMLOOK.dll"),"?getTextHeight@OLFormatEditbox@CEGUI@@QBEMXZ")(edit)<<" hp="<<Export<float (__thiscall*)(const void*,const void*,float)>(dll,"?getTextExtent@Font@CEGUI@@QBEMABVString@2@M@Z")(font,hp.Data(),1.f)<<std::endl;
  }
  page.BindParent(false);page.BindParent(true);page.RefreshSequence(sequences[0],3);reference_reopen=snapshot();
  page.BindParent(false);page.Close();
 }
 Check(ui.RetireCombatMainLayout(),"retire original Main oracle before modern construction");
 ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("main input leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
 unsigned clicks{},captures{};
 {
  pal4::NativeCombatMainWindow page(ui,root);auto view=ui.UiPresentation()->CombatMain();Check(bool(view),"production main factory");Check(!ui.RetireCombatMainLayout(),"live source Main owner protected");Check(pal4::rmlui::test::SourceLayoutAbsent(ui,"CombatMainWindow"),"old Main source controls remain");page.BindParent(true);
  // Retain the font oracle even when page geometry fails. Single/pair extents
  // distinguish right ink bounds from advance; a fixed tooltip padding cannot.
  {
   const auto metrics=pal4::rmlui::FontMetrics("pal4-dialog_simsun",20);std::ofstream report(out/"font-metrics.json");
   report<<"{\"font\":\"dialog_simsun\",\"source_size\":20,\"scope\":\"original DLL versus RmlUi ASCII single/pair extents, not equivalence acceptance\",\"glyphs\":[";
   for(unsigned i=0;i<original_glyphs.size();++i){if(i)report<<',';const auto code=char32_t(i+32);report<<"{\"codepoint\":"<<unsigned(code)<<",\"original_single\":"<<original_glyphs[i][0]<<",\"original_pair\":"<<original_glyphs[i][1]<<",\"rmlui_single\":"<<metrics.extent(std::u32string(1,code))<<",\"rmlui_pair\":"<<metrics.extent(std::u32string(2,code))<<'}';}
   report<<"]}";report.close();Check(bool(report),"font metrics oracle output");
  }
  Check(!ui.CombatLayoutRoot(pal4::NativeCombatLayout::Main)&&page.Root()==ui.CombatLayoutIdentity(pal4::NativeCombatLayout::Main)&&view->Presented(),"modern Main source identity/root lifetime");
  const auto b=page.SequenceBounds();for(unsigned i=0;i<4;++i)Check(b[i]==source_bounds[i],"original sequence bounds");
  const auto compare=[&](const Values& source,bool tooltip){for(unsigned i=0;i<12;++i){if(tooltip&&i<10)continue;if(!tooltip&&i>=10)continue;const auto r=view->Rectangle(Names[i]);
   Check(view->IsVisible(Names[i],true)==source.visible[i],"source visibility");
   for(unsigned j=0;j<4;++j)if(std::abs(r[j]-source.rect[i][j])>.03f){std::cerr<<"geometry "<<Names[i]<<" component="<<j<<" old="<<source.rect[i][j]<<" modern="<<r[j]<<'\n';throw std::runtime_error("source geometry");}}
   if(!tooltip)Check(view->Snapshot().controls.at("guaishuliang").text==source.count,"source combat count");else Check(view->Snapshot().controls.at("EditMonsterInfo").text==source.text,"source tooltip text/markup");};
  for(unsigned n=0;n<sequences.size();++n){page.RefreshSequence(sequences[n],3);compare(reference[n],false);}
  for(unsigned n=0;n<4;++n){std::cerr<<"main checkpoint: tooltip "<<n<<std::endl;tip.monster=n%2==0;tip.text=n>1?"Monster longer name":"Monster";Check(page.DisplayTooltip(tip,5,{100.f+40*n,120.f}),"modern tooltip");const auto extent=view->TextExtent("EditMonsterInfo");std::cerr<<"modern tooltip metrics "<<n<<" width="<<extent[0]<<" height="<<extent[1]<<std::endl;compare(tooltips[n],true);}
  page.BindClickHandler([&](unsigned){++clicks;return true;});const auto point=MAKELPARAM(400,400);
  for(auto m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"modern main root input");page.RethrowClickError();Check(clicks==1,"synchronous main root click");
  (void)ui.ProcessMouseMessage(frame.window,WM_LBUTTONDOWN,MK_LBUTTON,point);(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);(void)ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,point);Check(clicks==1,"main cancelled pointer");
  Check(frame.Begin()&&ui.Render(),"main render");const auto pixels=frame.ReadPixels();std::ofstream f(out/"main.rgba",std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f)&&pixels.size()==800*600*4,"main framebuffer");++captures;
  page.BindParent(false);Check(!view->Snapshot().document_open,"main hide release");page.BindParent(true);page.RefreshSequence(sequences[0],3);compare(reference_reopen,false);
  page.BindParent(false);page.Close();Check(!view->Snapshot().document_open,"main close release");
 }
 std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"scope\":\"original Main sequence and tooltip rules over DLL/value views; fixture actor data\",\"legacy_layout_absent\":true,\"source_control_count\":17,\"live_owner_retirement_rejected\":true,\"sequence_cases\":12,\"tooltip_cases\":4,\"pointer_clicks\":"<<clicks<<",\"captures\":"<<captures<<",\"actual_battle\":false,\"all_ui_migrated\":false}";
 }
 ui.Stop();
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: main-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Main component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
