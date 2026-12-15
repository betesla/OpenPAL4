#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/combat/native_combat_role_state_elements.h"
#include "ui/game/native_control_page_binding.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "native_source_layout_absence.h"
#include <rtfsyst.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
 Check(!std::filesystem::exists(out),"use a new Role evidence directory");std::filesystem::create_directories(out);
 pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Role frame");
 RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"Role client area");
 struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"Role filesystem");
 pal4::NativeCeguiUiSession ui;
 if(!ui.Start(root,800,600)||!ui.LoadOriginalPuzzleFont(root)||!ui.InitializeWidgetRendering(root)||!ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")||!ui.LoadOriginalMainLayout()||!ui.HideMainLayout()||!ui.EnsureOriginalSystemBoldFont()||!ui.LoadOriginalMinimapLayout(root)||!ui.LoadOriginalCombatLayouts(root))throw std::runtime_error(ui.LastError());
 const auto module=GetModuleHandleW(L"CEGUIBase.dll");
 std::array<unsigned,131> old_image{};std::map<unsigned,std::array<float,4>> original;
 std::array<float,9> widths{};
 std::map<unsigned,std::array<unsigned,2>> formats;
 std::map<std::string,std::array<float,4>> source_rectangles;
 pal4::portable::DialogAssets source([&ui](auto member){return ui.ReadUiResource(member);});
 {pal4::NativeCombatRoleStateElements old(ui,old_image);Check(old.ControlCount()==61&&old.SubscriptionCount()==4,"original Role construction");Check(!ui.RetireCombatRoleLayout(),"live original Role protected");
  const auto remember=[&](unsigned i){const auto w=old_image[i];const auto p=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(w);original[i]={p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};};
  for(unsigned i=37;i<68;++i)remember(i);for(unsigned i=101;i<131;++i)remember(i);
  const auto manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
  for(const auto& c:source.ControlTree("CombatRoleState")){
   pal4::detail::NativeString name(module,"CombatRoleState/"+c.name);
   const auto w=reinterpret_cast<unsigned>(pal4::detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data()));
   const auto p=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(w);source_rectangles[c.name]={p.x,p.y,*reinterpret_cast<const float*>(w+268u),*reinterpret_cast<const float*>(w+272u)};
  }
  for(unsigned base:{37u,40u,43u})for(unsigned slot=0;slot<3;++slot){const auto w=old_image[base+slot];
   const auto h=pal4::detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getHorizontalFormatting@StaticText@CEGUI@@QBE?AW4HorzFormatting@12@XZ")(reinterpret_cast<void*>(w));
   const auto v=pal4::detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getVerticalFormatting@StaticText@CEGUI@@QBE?AW4VertFormatting@12@XZ")(reinterpret_cast<void*>(w));formats[base+slot]={h,v};std::cerr<<"Role source bitmap format "<<base+slot<<" "<<h<<","<<v<<'\n';
  }
  unsigned i{};for(unsigned base:{28u,31u,34u})for(unsigned role=0;role<3;++role)widths[i++]=std::bit_cast<float>(old_image[base+role]);
  for(unsigned base:{37u,40u,43u})for(unsigned slot=0;slot<3;++slot){pal4::detail::NativeString text(module,"1234");pal4::detail::Export<void (__thiscall*)(void*,const void*)>(module,"?setText@Window@CEGUI@@QAEXABVString@2@@Z")(reinterpret_cast<void*>(old_image[base+slot]),text.Data());}
  Check(ui.SetCombatLayoutVisible(pal4::NativeCombatLayout::Role,true)&&frame.Begin()&&ui.Render(),"original Role framebuffer");
  const auto pixels=frame.ReadPixels();std::ofstream capture(out/"original-role.rgba",std::ios::binary);capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(capture),"original Role capture");
  Check(ui.SetCombatLayoutVisible(pal4::NativeCombatLayout::Role,false),"hide original Role");
 }
 Check(ui.RetireCombatRoleLayout(),"retire closed Role oracle");
 ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("Role input leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
 {
  std::array<unsigned,131> image{};pal4::NativeCombatRoleStateElements page(ui,image);const auto binding=page.Presentation();Check(bool(binding),"Role production view binding");auto view=binding->view;
  Check(page.SubscriptionCount()==0&&page.PresentationSubscriptionCount()==4&&page.TemporaryAllocations()==0,"Role four view subscriptions without DLL callbacks");
  unsigned i{};for(unsigned base:{28u,31u,34u})for(unsigned role=0;role<3;++role){const auto value=std::bit_cast<float>(image[base+role]);if(std::abs(widths[i]-value)>1e-6f){std::cerr<<"Role initial width old="<<widths[i]<<" modern="<<value<<'\n';throw std::runtime_error("Role initial bar width");}++i;}
  view->SetPresented(true);
  Check(!ui.RetireCombatRoleLayout(),"live source Role protected");
  Check(!ui.CombatLayoutRoot(pal4::NativeCombatLayout::Role)&&pal4::rmlui::test::SourceLayoutAbsent(ui,"CombatRoleState"),"all source Role DLL controls absent");
  for(const auto& [name,rect]:source_rectangles){const auto current=view->Rectangle(name);for(unsigned j=0;j<4;++j)if(std::abs(rect[j]-current[j])>.03f){std::cerr<<"Role source geometry "<<name<<" "<<j<<" expected "<<rect[j]<<" actual "<<current[j]<<'\n';throw std::runtime_error("Role full source geometry");}}
  Check(source_rectangles.size()==71,"all Role source rectangles");
  for(const auto& [index,format]:formats)Check(view->Snapshot().controls.at(binding->Name(image[index])).bitmap_format==format,"original Role bitmap formatting");
  bool duplicate_rejected{};try{std::array<unsigned,131> duplicate{};pal4::NativeCombatRoleStateElements other(ui,duplicate);}catch(const std::logic_error&){duplicate_rejected=true;}
  Check(duplicate_rejected&&view->Presented(),"duplicate source owner cannot unbind/hide live Role");
  page.SetSubstitutionActor(image[64],0x123400u);Check(page.SubstitutionActor(image[64])==0x123400u,"owner-local substitution identity");page.SetSubstitutionActor(image[64],0u);
  for(const auto& [index,rect]:original){const auto current=view->Rectangle(binding->Name(image[index]));for(unsigned component=0;component<4;++component)if(std::abs(rect[component]-current[component])>.03f){std::cerr<<"Role geometry index="<<index<<" component="<<component<<" old="<<rect[component]<<" modern="<<current[component]<<'\n';throw std::runtime_error("Role source geometry");}}
  for(unsigned base:{37u,40u,43u})for(unsigned slot=0;slot<3;++slot){const auto& name=binding->Name(image[base+slot]);view->SetText(name,"1234");Check(view->Snapshot().controls.at(name).bitmap_font=="fonts/Figures5.font","Role source bitmap digits");}
  const auto& bar=binding->Name(image[49]);const auto rect=view->Rectangle(bar);view->SetSize(bar,{0,rect[3]});Check(view->Rectangle(bar)[2]==0,"Role empty health bar");view->SetSize(bar,{rect[2],rect[3]});
  unsigned clicks{};page.BindHandler([&](unsigned method,unsigned event){Check(method==0x551c70u||method==0x551c30u,"Role original callback method");Check(*reinterpret_cast<const unsigned*>(event+8u)!=0,"Role original event control");++clicks;return true;});
  for(const auto index:{64u,65u,66u,49u}){const auto& name=binding->Name(image[index]);const auto bounds=view->Rectangle(name);bool hit{};
   for(int y=int(bounds[1])+1;y<bounds[1]+bounds[3]&&!hit;++y)for(int x=int(bounds[0])+1;x<bounds[0]+bounds[2];++x)if(view->HitControl(float(x),float(y))==name){const auto point=MAKELPARAM(x,y);
    if(index==64u){for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN})Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"Role cancelled pointer down");(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_CANCELMODE,0,0);(void)ui.ProcessMouseMessage(frame.window,WM_LBUTTONUP,0,point);Check(clicks==0,"Role pointer cancel");}
    for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})Check(ui.ProcessMouseMessage(frame.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"Role native ordinary pointer");hit=true;break;}
   Check(hit,"Role actual pointer source hit");page.RethrowError();
  }
  Check(clicks==4,"Role synchronous pointer callbacks");
  Check(frame.Begin()&&ui.Render(),"Role framebuffer");const auto pixels=frame.ReadPixels();std::ofstream capture(out/"role.rgba",std::ios::binary);capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(capture),"Role capture");
  view->SetPresented(false);view->SetPresented(true);Check(view->Snapshot().controls.at(binding->Name(image[37])).bitmap_font=="fonts/Figures5.font","Role font survives reopen");
  page.Close();Check(!view->Snapshot().document_open,"Role closes document");
  std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"legacy_layout_absent\":true,\"source_layout_controls\":71,\"source_geometry_controls\":71,\"source_font_format_controls\":9,\"live_owner_retirement_rejected\":true,\"duplicate_owner_preserved\":true,\"source_controls\":61,\"geometry_controls\":61,\"bar_widths\":9,\"bitmap_controls\":9,\"pointer_callbacks\":"<<clicks<<",\"actual_battle\":false,\"game_click_consumers\":false,\"all_ui_migrated\":false}";
 }
 ui.Stop();
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"Role-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Role component");return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
