#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "native_trade_legacy_boundary.h"
#include "ui/game/native_trade_window.h"
#include "ui/game/native_ui_collection_objects.h"
#include "ui/game/native_ui_component_resource.h"
#include "ui/game/native_ui_world_prerender.h"
#include "ui/game/native_ui_camera.h"
#include "core/effects/native_effect_scene_session.h"
#include "core/resources/native_game_database.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/effects/native_normal_map_lights.h"
#include "core/compat/rw_plugin_8449_native.h"
#include "core/compat/rw_plugin_8450_native.h"
#include "core/compat/rw_plugin_8451_native.h"
#include "core/compat/rw_plugin_8452_native.h"
#include "ui/game/control_page_view.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#include "../support/native_system_property_probe.h"
#include <rpusrdat.h>
#include <rphanim.h>
#include <rpskin.h>
#include <rpnormmap.h>
#include <rpmatfx.h>
#include <rpuvanim.h>
#include <rpptank.h>
#include <rpspline.h>
#include <rpcollis.h>
#include <rtanim.h>
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <cmath>

namespace {
void Check(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
unsigned Word(unsigned p){return *reinterpret_cast<const unsigned*>(p);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"new production Trade evidence required");std::filesystem::create_directories(out);pal4::test::NativeExceptionTrace trace;
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600,[]{(void)RpUserDataPluginAttach();return RpSplinePluginAttach()&&RpPTankPluginAttach()&&RpCollisionPluginAttach()&&RpHAnimPluginAttach()&&RtAnimInitialize()&&RpSkinPluginAttach()&&RpNormMapPluginAttach()&&RpMatFXPluginAttach()&&RpUVAnimPluginAttach()&&pal4::NativeRwPlugin8451Lifecycle::Attach()&&pal4::NativeRwPlugin8449Lifecycle::Attach()&&pal4::NativeRwPlugin8450Lifecycle::Attach()&&pal4::NativeRwPlugin8452Lifecycle::Attach();},4*1024*1024)&&!IsWindowVisible(frame.window),"hidden production Trade host");
    RECT window{0,0,800,600};Check(AdjustWindowRect(&window,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,window.right-window.left,window.bottom-window.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"hidden Trade client input geometry");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"production Trade filesystem");
    struct Directory{std::filesystem::path old=std::filesystem::current_path();~Directory(){std::filesystem::current_path(old);}}directory;std::filesystem::current_path(root);
    pal4::NativePkFileManagerRuntime packages;std::array<unsigned,20> filesystem{};filesystem[10]=0x1010;packages.ProcessPackFiles(packages.InitializePackFileManager(),Address(filesystem.data()));Check(packages.LoadAllScripts()!=0,"production Trade package startup");
    pal4::NativePalGameIVTextureStorage game([](unsigned dictionary){RwTexDictionaryDestroy(reinterpret_cast<RwTexDictionary*>(dictionary));});(void)game.Construct();
    {
    RwBBox bounds{{10000,10000,10000},{-10000,-10000,-10000}};std::unique_ptr<RpWorld,decltype(&RpWorldDestroy)> world(RpWorldCreate(&bounds),&RpWorldDestroy);Check(bool(world)&&RpWorldAddCamera(world.get(),frame.camera),"production Trade SDK world");
    struct CameraWorld{RpWorld* world;RwCamera* camera;~CameraWorld(){RpWorldRemoveCamera(world,camera);}}camera_world{world.get(),frame.camera};
    Check(pal4::NativeUiCamera::ConfigureLogo(frame.frame),"original collection UI camera configuration");RwFrameUpdateObjects(frame.frame);RwCameraSetNearClipPlane(frame.camera,1);RwCameraSetFarClipPlane(frame.camera,2000);
    std::unique_ptr<RpLight,decltype(&RpLightDestroy)> ambient(RpLightCreate(rpLIGHTAMBIENT),&RpLightDestroy);const RwRGBAReal white{1,1,1,1};Check(bool(ambient)&&RpLightSetColor(ambient.get(),&white)&&RpWorldAddLight(world.get(),ambient.get()),"Trade world ambient light");
    struct LightWorld{RpWorld* world;RpLight* light;~LightWorld(){RpWorldRemoveLight(world,light);}}light_world{world.get(),ambient.get()};pal4::NativeNormalMapLights lighting;
    pal4::NativeGameDatabase database;Check(database.Load(root),"production Trade database");pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"production Trade original startup");
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("Trade fixture does not dispatch menu commands");},[&](auto member){return ui.ReadUiResource(member);}));
    unsigned pointer_events{},focus_cancels{},captures{},world_pixels{},closed_observations{},prompts{};std::vector<std::string> stages;
    pal4::test::NativeTradeCompositionHooks hooks;
    hooks.pointer=[&](unsigned message,float x,float y){const auto point=MAKELPARAM(static_cast<short>(std::lround(x)),static_cast<short>(std::lround(y)));Check(ui.UiPresentation()->ProcessMessage(Address(frame.window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"formal Win32 presentation handles Trade pointer/focus");++pointer_events;if(message==WM_KILLFOCUS)++focus_cancels;};
    hooks.observe=[&](std::string_view stage,pal4::NativeTradeWindow& page,pal4::NativeUiCollectionObjects& objects,pal4::NativeEffectSceneSession& effects,unsigned manager){
        Check(!page.RootAddress()&&pal4::rmlui::test::TradeLegacyLayoutAbsent(ui),"production Trade must not create any source DLL controls");
        stages.emplace_back(stage);const auto view=page.Presentation();Check(view&&ui.UiPresentation()->Trade()==view,"production factory owns the live Trade view");
        if(!view->Presented()){Check(!view->Snapshot().document_open,"closed Trade releases its document");(void)view->ListSnapshot("List");Check(!view->Snapshot().document_open,"closed snapshot must not open a document");++closed_observations;return;}
        if(ui.UiPresentation()->ActivePromptOrder())++prompts;
        for(const auto offset:{0x11cu,0x120u})if(auto* object=objects.Find(Word(page.FrameAddress()+offset)))objects.Advance(object->Address(),0);
        (void)effects.UpdateUiEffects(.016);
        Check(frame.Begin(),"Trade empty framebuffer");const auto blank=frame.ReadPixels();Check(frame.Begin(),"Trade source world framebuffer");pal4::NativeUiWorldPreRender(manager,Address(frame.camera),objects,effects);const auto pixels=frame.ReadPixels();unsigned changed{};for(std::size_t p=0;p<pixels.size();p+=4)if(pixels[p]!=blank[p]||pixels[p+1]!=blank[p+1]||pixels[p+2]!=blank[p+2])++changed;world_pixels+=changed;
        Check(frame.Begin(),"Trade source world and RmlUi framebuffer");pal4::NativeUiWorldPreRender(manager,Address(frame.camera),objects,effects);ui.UiPresentation()->AdvanceTime(.016f);ui.UiPresentation()->Render();const auto combined=frame.ReadPixels();Check(combined.size()==800*600*4&&combined!=pixels,"formal Trade Render draws UI without an underlying System page");
        std::ofstream image(out/(std::to_string(captures++)+"-"+std::string(stage)+".rgba"),std::ios::binary);image.write(reinterpret_cast<const char*>(combined.data()),combined.size());
    };
    pal4::test::VerifyNativeTradeWindowComposition(root,ui,database,packages,game,world.get(),frame.camera,hooks);
    Check(pointer_events>20&&focus_cancels==1&&captures>=10&&closed_observations==1&&prompts>=4&&world_pixels>0,"production Trade coverage");Check(!ui.UiPresentation()->Trade(),"production factory releases retired Trade view");ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"production UI textures balanced");
    std::ofstream cases(out/"stages.json");cases<<'[';for(unsigned n=0;n<stages.size();++n){if(n)cases<<',';cases<<std::quoted(stages[n]);}cases<<']';
    std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"legacy_layout_absent\":true,\"production_trade_view\":true,\"actual_transactions\":true,\"actual_models_details_comparison\":true,\"original_flower_lh_lifecycle\":true,\"source_ui_camera_setup\":true,\"source_world_prerender\":true,\"formal_win32_pointer\":true,\"focus_cancel\":true,\"modal_gate\":true,\"close_reopen_retirement\":true,\"snapshot_does_not_reopen\":true,\"natural_npc_flow\":false,\"game_state_return\":false,\"framebuffer_captures\":"<<captures<<",\"pointer_events\":"<<pointer_events<<",\"world_changed_pixels\":"<<world_pixels<<",\"prompt_stages\":"<<prompts<<"}";
    }
    game.Destroy();
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"production-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("production Trade composition");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
