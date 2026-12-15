#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "core/combat/native_combat_hints.h"
#include "ui/game/native_common_dialog_layout.h"
#include "core/session/native_game_timer_queue.h"
#include "ui/game/slot_list_view.h"
#include "ui/game/ui_resources.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "native_source_layout_absence.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <array>
#include <algorithm>
#include <cmath>
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
constexpr std::array<std::string_view,3> source_members{
 "layouts/MainWindow.xml","imagesets/8000.png","fonts/Dialog_SIMSUN.font"};
void CheckIndependentResources(const std::filesystem::path& root,const std::filesystem::path& out){
 const auto cwd=std::filesystem::current_path();
 Check(!GetModuleHandleW(L"CEGUIBase.dll")&&!GetModuleHandleW(L"OIRAMLOOK.dll"),"independent reader starts before UI DLLs");
 pal4::portable::UiResources first(root),second(root);
 for(const auto member:source_members){
  const auto bytes=first.Read(member);Check(bytes&&!bytes->empty()&&second.Read(member)==bytes,"independent readers return source XML/image/font bytes");
  std::string backslash(member);std::replace(backslash.begin(),backslash.end(),'/','\\');
  Check(first.Read(backslash)==bytes&&first.Read("gamedata/ui/"+std::string(member))==bytes&&
        first.Read(root.generic_string()+"/GAMEDATA/UI/"+std::string(member))==bytes,"source path aliases preserve bytes");
 }
 Check(!first.Read("layouts/not-a-source-page.xml"),"missing source member is unavailable");
 for(const auto invalid:{"","/layouts/MainWindow.xml","../layouts/MainWindow.xml","layouts/../MainWindow.xml","layouts//MainWindow.xml","layouts/./MainWindow.xml","layouts/","C:/layouts/MainWindow.xml"})
  Check(!first.Read(invalid),"invalid source member rejected");
 Check(!first.Read(std::string("layouts/MainWindow.xml\0ignored",30)),"embedded NUL rejected");
 const auto private_root=out/"thumbnail-fixture";std::filesystem::create_directories(private_root/"save");
 const std::vector<std::uint8_t> expected{137,80,78,71,13,10,26,10};
 for(const auto slot:{0,99}){std::ofstream file(private_root/"save"/(std::to_string(slot)+".png"),std::ios::binary);file.write(reinterpret_cast<const char*>(expected.data()),expected.size());Check(bool(file),"private thumbnail fixture written");}
 for(const auto member:{"save/0.png","save/00.png","save/99.png"})Check(pal4::portable::ReadUiSaveThumbnail(private_root,member)==expected,"canonical slot thumbnail bytes");
 for(const auto member:{"save/100.png","save/-1.png","save/+0.png","save/.png","save/../0.png","save/0.png/extra","save/1.png","save\\0.png"})
  Check(!pal4::portable::ReadUiSaveThumbnail(private_root,member),"invalid or missing thumbnail unavailable");
 Check(std::filesystem::current_path()==cwd,"source reads preserve cwd");
 Check(!GetModuleHandleW(L"CEGUIBase.dll")&&!GetModuleHandleW(L"OIRAMLOOK.dll"),"independent reads do not load UI DLLs");
}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
 Check(!std::filesystem::exists(out),"use a new source startup evidence directory");std::filesystem::create_directories(out);
 CheckIndependentResources(root,out);
 // An empty private directory has no CEGUI DLL. Lifecycle and coordinate
 // values must work there without borrowing a legacy instance or its renderer.
 const auto empty_root=out/"ordinary-root";std::filesystem::create_directory(empty_root);
 for(const auto size:{std::array<unsigned,2>{800,600},{1024,768},{1280,800},{1920,1080}}){
  pal4::NativeCeguiUiSession session;
  Check(!session.StartPresentation(empty_root,0,size[1])&&!session.Started()&&!session.SystemAddress(),"invalid size leaves session stopped");
  Check(session.StartPresentation(empty_root,size[0],size[1])&&session.Started()&&!session.SystemAddress()&&
        !session.LegacyRendererPresent()&&!session.LegacyProviderAddress()&&!GetModuleHandleW(L"CEGUIBase.dll"),"ordinary lifecycle requires no old module");
  Check(!session.StartPresentation(empty_root,size[0],size[1])&&session.Started(),"duplicate start preserves existing owner");
  pal4::NativeCeguiUiSession second;Check(!second.StartPresentation(empty_root,800,600)&&!second.Started(),"concurrent owner rejected");
  Check(!session.LoadOriginalPuzzleFont(empty_root)&&!session.LegacyPackageAssetsBound()&&!GetModuleHandleW(L"CEGUIBase.dll"),"legacy resources cannot bootstrap CEGUI in an ordinary session");
  const std::array<float,2> point{float(size[0])*.5f,float(size[1])*.5f};
  const auto logical=session.SceneScreenToUi(point),roundtrip=session.UiToSceneScreen(logical);
  Check(std::abs(logical[0]-400.f)<.001f&&std::abs(logical[1]-300.f)<.001f&&
        std::abs(roundtrip[0]-point[0])<.001f&&std::abs(roundtrip[1]-point[1])<.001f,"original coordinate plan preserves screen centre and inverse");
  Check(session.OverlayQueueEnabled()&&!session.QueuedOverlayCount(),"ordinary queue default");
  session.SetOverlayQueueEnabled(false);Check(!session.OverlayQueueEnabled(),"ordinary queue disables without renderer");
  session.SetOverlayQueueEnabled(true);session.ClearQueuedOverlays();
  session.Stop();session.Stop();Check(!session.Started()&&!session.UiRootIdentity()&&!session.SystemAddress()&&
        !session.LegacyRendererPresent()&&!session.LegacyProviderAddress()&&!session.OverlayQueueEnabled()&&!GetModuleHandleW(L"CEGUIBase.dll"),"ordinary Stop is idempotent without DLL cleanup");
 }
 pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden source startup host");
 struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"source startup filesystem");
 pal4::NativeCeguiUiSession ui;Check(ui.StartPresentation(root,800,600)&&!ui.HasDesktop()&&!ui.UiRootIdentity(),"source session starts without a legacy Desktop before presentation");
 Check(!GetModuleHandleW(L"OIRAMLOOK.dll"),"startup begins without legacy widget DLL");
 Check(!ui.PrepareUiResourceAccess(out),"source reader rejects a different game owner");
 Check(ui.PrepareUiResourceAccess(root)&&ui.PrepareUiResourceAccess(root),"source resource access is idempotent");
 const auto main=ui.ReadUiResource("layouts/MainWindow.xml");Check(main&&!main->empty(),"source XML reader ready before presentation");
 pal4::portable::DialogAssets source([&](auto name){return ui.ReadUiResource(name);});
 const auto main_controls=source.ControlTree("MainWindow").size(),save_controls=source.ControlTree("savewindow").size();
 Check(main_controls>0&&save_controls>0,"source Main and Save control trees");
 unsigned commands{};
 // Fail after the first face has loaded, then retry on the same renderer/device.
 // Neither missing definitions nor malformed font bytes may use exported fonts.
 for(const bool corrupt:{false,true}){
  bool rejected=false;
  try{auto invalid=pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/(corrupt?"bad-font.log":"missing-font.log")).string(),[](int){},
    [&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
      if(!corrupt&&name=="fonts/System.font")return {};
      if(corrupt&&name=="fonts/simsun.ttc")return std::vector<std::uint8_t>{1,2,3};
      return ui.ReadUiResource(name);
    });
  }catch(const std::exception&){rejected=true;}
  Check(rejected&&!ui.HasUiPresentation()&&!ui.UiRootIdentity(),"source font failure must reject startup without a fallback owner");
 }
 ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](int){++commands;},[&](auto name){return ui.ReadUiResource(name);}));
 const auto verify=[&]{
  Check(ui.SourceUiResourcesReady()&&!ui.LegacyPackageAssetsBound(),"modern reader owns package without binding legacy adapters");
  Check(!ui.MainRootAddress()&&!ui.HasMainLayout()&&!ui.HasMainMenuButtons()&&!ui.HasSaveLayout(),"modern startup owns no legacy Main/Save layouts");
  Check(!ui.ResourceLoads()&&!ui.TextureLoads()&&!ui.GlyphTextureCreates()&&!ui.LegacyKeyboardSubscriptionCount(),"modern startup requests no DLL layout/font/imageset/texture resources");
  Check(!GetModuleHandleW(L"OIRAMLOOK.dll"),"modern startup does not register legacy widget factories");
  Check(pal4::rmlui::test::SourceLayoutAbsent(ui,"MainWindow")&&pal4::rmlui::test::SourceLayoutAbsent(ui,"savewindow","saveWindow/"),"all Main/Save source identities absent from DLL registry");
  Check(!ui.HasDesktop()&&ui.UiRootIdentity()==reinterpret_cast<unsigned>(&ui),"ordinary hierarchy root is the live session owner, not a DLL window");
  Check(pal4::rmlui::test::LegacyUiObjectsAbsent(ui)&&!GetModuleHandleW(L"CEGUIBase.dll")&&
        !ui.SystemAddress()&&!ui.LegacyRendererPresent()&&!ui.LegacyProviderAddress(),
        "ordinary startup constructs no CEGUI System/renderer/provider or module");
 };
 verify();
 {
  std::array<std::uint32_t,0x224u/4u> manager{};
  // No legacy System is published. Input still reaches the real modern
  // presentation and leaves world mouse input available to the game.
  Check(!ui.ProcessFrameMessage(reinterpret_cast<unsigned>(manager.data()),frame.window,
        WM_MOUSEMOVE,0,(20u<<16)|20u)&&manager[0x198u/4u]==0u,
        "source frame mouse works without a System slot");
  reinterpret_cast<std::uint8_t*>(manager.data())[0x221u]=1u;
  Check(!ui.ProcessFrameMessage(reinterpret_cast<unsigned>(manager.data()),frame.window,
        WM_RBUTTONUP,0,(20u<<16)|20u)&&manager[0x198u/4u]==0u,
        "source right-click Escape down/up works without publishing a System");
 }
 Check(ui.ShowMainLayout()&&ui.UiPresentation()->Visible()&&ui.AdvanceTime(.125f)&&frame.Begin()&&ui.Render(),"source main opens and draws without DLL Main layout");
 const auto pixels=frame.ReadPixels();Check(pixels.size()==800u*600u*4u&&ui.RenderCalls()==0,"source main framebuffer without old renderer");
 std::ofstream capture(out/"main.rgba",std::ios::binary);capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(capture),"source main capture");
 Check(ui.HideMainLayout()&&!ui.UiPresentation()->Visible()&&ui.ShowMainLayout()&&ui.HideMainLayout(),"source main close and reopen");
 for(const auto kind:{pal4::NativeCommonDialogLayout::Kind::common,pal4::NativeCommonDialogLayout::Kind::yes_no}){
  pal4::NativeCommonDialogLayout prompt(nullptr,ui,root,kind);
  Check(prompt.Identity()&&!prompt.RootAddress(),"ordinary prompt has no DLL window");
  const auto show=[&]{if(kind==pal4::NativeCommonDialogLayout::Kind::common)prompt.Show(U"Source prompt",3u,{},[](auto,auto){});
                     else prompt.ShowYesNo("Source Yes/No",[](auto,auto){});};
  show();Check(prompt.Visible()&&frame.Begin()&&ui.Render(),"actual prompt controller draws without a CEGUI module");(void)frame.ReadPixels();
  prompt.Close();Check(!prompt.Visible(),"ordinary prompt closes");show();prompt.Close();
  Check(!GetModuleHandleW(L"CEGUIBase.dll")&&!ui.SystemAddress(),"prompt reopen never bootstraps a legacy System");
 }
 Check(ui.ShowOriginalLoadingLayout(root)&&ui.UpdateLoadingProgress(.25f)&&frame.Begin()&&ui.Render(),"source Loading after asset-free startup");
 (void)frame.ReadPixels();Check(ui.HideLoadingLayout(),"source Loading close");
 {const auto save=ui.UiPresentation()->CreateSaveSlotList();Check(bool(save),"source Save factory");
 save->SetPresented(true);Check(save->Presented()&&frame.Begin()&&ui.Render(),"source Save opens without legacy bootstrap layout");(void)frame.ReadPixels();
 save->SetPresented(false);save->SetPresented(true);save->SetPresented(false);
 Check(!save->InvalidateThumbnail(99)&&!save->Snapshot().document_open,"invalidating an uncached thumbnail does not open the closed view");}
 Check(ui.LoadOriginalSystemToolbarLayout(root)&&ui.LoadOriginalSystemSettingLayout(root),"source toolbar and settings prepare without legacy adapter binding");
 Check(!ui.BindSystemSettingParent(true,ui.UiRootIdentity()+4u)&&ui.BindSystemSettingParent(true,ui.UiRootIdentity())&&ui.BindSystemSettingParent(false),"ordinary parent accepts its owner and rejects unrelated identities");
 {pal4::NativeGameTimerQueue timers([](auto,auto){throw std::runtime_error("source preparation must not execute game timers");});
  std::array<std::uint32_t,0x224u/4u> manager{};manager[0x1a0u/4u]=timers.Construct();
  pal4::NativeCombatHints hints(ui,timers,reinterpret_cast<unsigned>(manager.data()),[&](unsigned index){return ui.UiPresentation()->CreateCombatHint(index);});
  Check(hints.Ensure(1)&&hints.Ensure(2)&&!hints.Root(1)&&!hints.Root(2),"ordinary combat notices prepare without legacy resources or roots");
  for(unsigned i=0;i<4;++i){const auto address=hints.ReserveLevelUp(i);Check(hints.ConstructLevelUp(address,"CombatEndingLevelUpHint"+std::to_string(i))==address&&!hints.LevelUpRoot(i),"ordinary level-up hint prepares without legacy roots");}
  hints.Close();}
 verify();Check(commands==0&&ui.RenderCalls()==0,"source startup generates no game actions or old renderer calls");
 ui.Stop();
 Check(!ui.UiRootIdentity()&&!ui.HasDesktop()&&!ui.SourceUiResourcesReady()&&!ui.LegacyPackageAssetsBound()&&!ui.ReadUiResource("layouts/MainWindow.xml")&&!ui.ReadUiResource("save/0.png"),"stopped session releases root and reader and cannot read source or thumbnails");
 Check(ui.StartPresentation(root,800,600)&&!ui.HasDesktop()&&!ui.UiRootIdentity()&&!ui.SourceUiResourcesReady()&&ui.PrepareUiResourceAccess(root)&&ui.ReadUiResource("layouts/MainWindow.xml")==main&&!ui.LegacyPackageAssetsBound(),"session restart prepares a fresh independent reader without Desktop");
 ui.Stop();
 {pal4::NativeCeguiUiSession legacy;Check(legacy.Start(root,800,600)&&legacy.SystemAddress()&&legacy.LegacyRendererPresent()&&legacy.LegacyProviderAddress()&&GetModuleHandleW(L"CEGUIBase.dll")&&legacy.LoadOriginalPuzzleFont(root)&&legacy.LegacyPackageAssetsBound()&&!legacy.SourceUiResourcesReady(),"explicit legacy consumer retains package adapter");
  pal4::portable::UiResources independent(root);for(const auto member:source_members)Check(legacy.ReadUiResource(member)==independent.Read(member),"legacy provider and independent reader return identical source bytes");
  legacy.Stop();Check(!legacy.SystemAddress()&&!legacy.LegacyRendererPresent()&&!legacy.LegacyProviderAddress()&&legacy.StartPresentation(empty_root,800,600)&&!GetModuleHandleW(L"CEGUIBase.dll"),"retired legacy owner can restart as ordinary without its DLL");legacy.Stop();}
 std::ofstream report(out/"receipt.json");report<<"{\"status\":\"passed\",\"hidden_window\":true,\"main_source_controls\":"<<main_controls<<",\"save_source_controls\":"<<save_controls<<",\"source_reader_before_presentation\":true,\"independent_reader_without_ui_dlls\":true,\"source_path_contract\":true,\"private_thumbnails\":true,\"legacy_source_bytes_equal\":true,\"reader_stop_restart\":true,\"legacy_package_assets_bound\":false,\"foreign_root_rejected\":true,\"main_close_reopen\":true,\"loading\":true,\"save_close_reopen\":true,\"legacy_main_save_controls\":0,\"legacy_asset_loads\":0,\"legacy_texture_loads\":0,\"legacy_glyph_creates\":0,\"legacy_default_font\":false,\"legacy_default_sound_sink\":false,\"legacy_desktop_present\":false,\"legacy_gui_sheet_present\":false,\"ordinary_root_owner\":true,\"ordinary_parent_validation\":true,\"widget_dll_loaded\":false,\"legacy_renderer_calls\":0,\"compatibility_system_retained\":false,\"legacy_system_present\":false,\"legacy_renderer_present\":false,\"legacy_provider_address\":0,\"legacy_module_loaded\":false,\"ordinary_prompt_kinds\":2,\"ordinary_lifecycle_profiles\":4,\"ordinary_duplicate_rejected\":true,\"ordinary_legacy_bootstrap_rejected\":true,\"actual_gameplay\":false,\"all_ui_migrated\":false}";
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"source-startup GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("source startup component");return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
