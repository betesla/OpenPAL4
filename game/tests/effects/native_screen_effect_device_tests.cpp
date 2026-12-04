#include "core/effects/native_screen_effect_session.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/objects/native_base_object_memory.h"
#include "core/effects/screen_effect_script.h"
#include "core/tasks/timed_effect_state.h"
#include "ports/windows_rw/renderware/native_render_device_events.h"
#include "ports/windows_rw/renderware/native_game_device_resources.h"
#include "ui/game/native_pal_font_manager.h"
#include "core/effects/native_effect_scene_session.h"
#include "core/scripting/native_script_effect_runtime.h"
#include "core/scripting/script_effect_callbacks.h"
#include "core/combat/native_combat_system_image.h"
#include "core/combat/native_combat_actor_manager_owner.h"
#include "core/scripting/native_script_event_router.h"
#include "core/effects/native_matfx_script_session.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/d3d9_device_forwarder.h"
#include <rtfsyst.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <optional>

extern "C" IDirect3DDevice9* _RwD3DDevice;

namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct DeviceProbe final : pal4::test::D3D9DeviceForwarder {
    using D3D9DeviceForwarder::D3D9DeviceForwarder;
    std::optional<HRESULT> cooperative,presentation;
    unsigned resets{},presents{};
    HWND last_window{};
    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override {
        return cooperative?*cooperative:original_->TestCooperativeLevel();
    }
    HRESULT STDMETHODCALLTYPE Present(const RECT* from,const RECT* to,HWND window,const RGNDATA* dirty) override {
        ++presents;last_window=window;
        return presentation?*presentation:original_->Present(from,to,window,dirty);
    }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* params) override {++resets;return original_->Reset(params);}
};
void Run(const std::filesystem::path& root){
    const auto resource_root=std::filesystem::absolute(root);
    struct WorkingDirectory {
        std::filesystem::path prior=std::filesystem::current_path();
        ~WorkingDirectory(){std::filesystem::current_path(prior);}
    } working_directory;
    std::filesystem::current_path(resource_root);
    pal4::test::NativeFrameSession frame;
    Check(frame.Start(800,600) && !IsWindowVisible(frame.window),"hidden SDK frame");
    struct Files {
        bool opened=RtFSManagerOpen(4)!=FALSE;
        ~Files(){if(opened)RtFSManagerClose();}
    } files;
    Check(files.opened,"filesystem manager");
    auto directory=resource_root.string()+"\\";
    char name[]="cg";
    auto* filesystem=RtWinFSystemInit(16,directory.data(),name);
    Check(filesystem && RtFSManagerRegister(filesystem),"original resource filesystem");
    RtFSManagerSetDefaultFileSystem(filesystem);
    pal4::NativePkFileManagerRuntime packages;
    const auto manager=packages.InitializePackFileManager();
    packages.ProcessPackFiles(manager,reinterpret_cast<std::uint32_t>(filesystem));
    Check(packages.LoadAllScripts()!=0u,"original CPK catalog");
    const auto allocations=packages.AllocationCount();
    pal4::NativeBaseObjectMemory memory;
    pal4::ScreenEffectDispatcherState dispatcher{};
    dispatcher.tree_sentinel=0xfffffff0u;
    {
        pal4::NativeScreenEffectSession session(memory,packages,dispatcher);
        session.BindCamera(reinterpret_cast<std::uint32_t>(frame.camera));
        Check(session.Initialize(),"CG catalog initialization");
        for(const auto key:{12,2,10,12}){
            session.HandleScript(key);
            auto& shader=*reinterpret_cast<pal4::ScreenEffectState*>(dispatcher.current_handler);
            const auto saved=shader;
            const auto capture=dispatcher.frame_state;
            const auto render=[&]{
                auto* target=reinterpret_cast<RwCamera*>(session.BeginFrame());
                RwRGBA color{73,121,199,255};
                if(key==10)color={0,0,0,255};
                Check(RwCameraClear(target,&color,rwCAMERACLEARIMAGE)!=nullptr,"CG source clear");
                if(key==10){
                    const D3DRECT right{400,0,800,600};
                    auto* device=static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
                    Check(SUCCEEDED(device->Clear(1,&right,D3DCLEAR_TARGET,0xffffffffu,1.f,0)),
                        "CG source split across the center");
                }
                session.EndFrame();
                Check(frame.Begin(),"destination BeginUpdate after notifications");
                session.RenderPasses(0u);
                auto pixels=frame.ReadPixels();
                Check(pixels.size()==800u*600u*4u,"complete numerical GPU readback");
                return pixels;
            };
            const auto before=render();
            if(key==10){
                const auto sample=[&](std::size_t x){return before[(300u*800u+x)*4u];};
                Check(shader.vtable==0x8422c0u && shader.loaded && shader.enabled && shader.script,
                    "M13 native Blur shader is loaded and active");
                Check(sample(360)==0u && sample(440)==255u &&
                    sample(398)>16u && sample(398)<239u && sample(401)>16u && sample(401)<239u,
                    "original Blur mixes both sides of a sharp captured edge");
            }
            session.CallHandler(dispatcher.current_handler,0x28u);
            session.CallHandler(dispatcher.current_handler,0x2cu);
            Check(shader.script==saved.script && shader.loaded==saved.loaded &&
                shader.enabled==saved.enabled && dispatcher.frame_state==capture,
                "device notifications preserve the live shader/capture owner");
            shader.script=1u;shader.enabled=0u;
            session.CallHandler(dispatcher.current_handler,0x28u);
            session.CallHandler(dispatcher.current_handler,0x2cu);
            shader.loaded=0u;shader.enabled=1u;
            session.CallHandler(dispatcher.current_handler,0x28u);
            session.CallHandler(dispatcher.current_handler,0x2cu);
            shader=saved;
            Check(render()==before,"complete shader output survives device notification pair");
            pal4::GameManagerReset::StopActive(dispatcher,session);
        }
        session.HandleScript(6);
        auto& trails=*reinterpret_cast<pal4::TimedEffectState*>(dispatcher.current_handler);
        const auto count=memory.OutstandingAllocations();
        session.CallHandler(dispatcher.current_handler,0x28u);
        session.CallHandler(dispatcher.current_handler,0x2cu);
        Check(trails.loaded && trails.enabled && trails.camera_count==10 &&
            memory.OutstandingAllocations()==count,"timed trail device callbacks are empty");
    }
    Check(memory.OutstandingAllocations()==0u && packages.AllocationCount()==allocations,
        "CG notifications retain normal final resource ownership");
    {
        pal4::NativePalFontManager fonts([](std::uint32_t){});
        Check(fonts.FontCount()==3u,"three real original font resources");
        pal4::NativeEffectSceneSession effects(resource_root,packages);
        effects.BindCamera(reinterpret_cast<std::uint32_t>(frame.camera));
        pal4::NativeCombatSystemImage combat;
        pal4::NativeMatFxScriptSession combat_shader(packages,static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()));
        Check(combat_shader.Load(),"real independent MatFX owner");
        pal4::NativeGameDeviceResources resources{&fonts,nullptr,&effects,&combat,&combat_shader};
        (void)pal4::ScriptEffectCallbacks::PlayCallback(11,effects.Script());
        const auto render=[&]{
            auto* target=reinterpret_cast<RwCamera*>(effects.BeginScreenEffectFrame());
            RwRGBA color{73,121,199,255};
            Check(RwCameraClear(target,&color,rwCAMERACLEARIMAGE)!=nullptr,"resource CG source clear");
            effects.EndScreenEffectFrame();Check(frame.Begin(),"resource destination begin");
            effects.DrawScreenEffectFrame();
            Check(fonts.Draw("PAL4",{8,8,100,40},0u,0xffffffffu,0u)>0,"live font draws after reset");
            auto pixels=frame.ReadPixels();Check(pixels.size()==800u*600u*4u,"resource GPU readback");return pixels;
        };
        const auto baseline=render();
        DeviceProbe probe(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()));
        pal4::GameRenderState state(0u);
        state.Write(0u,reinterpret_cast<std::uint32_t>(frame.window));
        state.Write(0x560u,reinterpret_cast<std::uint32_t>(&probe));
        state.Write(0x538u,RwEngineGetCurrentVideoMode());
        unsigned losses{},restores{};
        pal4::NativeRenderDeviceEvents events(state,{
            [&]{++losses;return resources.Lost();},[&]{++restores;resources.Restored();}});
        Check(events.BeforeFrame()==1u && !losses && !restores,"healthy native preframe");
        probe.cooperative=D3DERR_DEVICELOST;
        Check(events.BeforeFrame()==0u && losses==1u && !restores,"loss skips state update before recovery");
        probe.cooperative=D3DERR_DEVICENOTRESET;
        Check(events.BeforeFrame()==1u && losses==2u && restores==1u,"shared reset-mode notification order");
        probe.cooperative.reset();
        Check(events.AfterFrame()==S_OK && probe.presents==1u && probe.last_window==frame.window,"actual postframe Present forwards game HWND");
        probe.presentation=D3DERR_DEVICELOST;
        (void)events.AfterFrame();Check(losses==3u && restores==1u,"postframe loss notifies actual owners");
        resources.Restored();probe.presentation.reset();
        Check(render()==baseline,"resource owners retain output after controlled loss/restore callbacks");
        // A real SDK window-resize reset releases/restores every video-memory
        // raster. Observe Reset without replacing its implementation.
        struct MainCamera {
            RwCamera* camera=RwCameraCreate();RwFrame* frame=RwFrameCreate();
            ~MainCamera(){if(camera){auto* raster=RwCameraGetRaster(camera);RwCameraSetRaster(camera,nullptr);RwCameraSetFrame(camera,nullptr);RwCameraDestroy(camera);if(raster)RwRasterDestroy(raster);}if(frame)RwFrameDestroy(frame);}
        } main;
        Check(main.camera && main.frame,"reset camera allocation");
        RECT size{};Check(GetClientRect(frame.window,&size),"initial reset camera dimensions");
        auto* raster=RwRasterCreate(size.right,size.bottom,0,rwRASTERTYPECAMERA);
        Check(raster!=nullptr,"reset camera raster");
        RwCameraSetFrame(main.camera,main.frame);RwCameraSetRaster(main.camera,raster);
        RwRGBA clear{11,22,33,255};Check(RwCameraClear(main.camera,&clear,rwCAMERACLEARIMAGE)!=nullptr,"initial primary camera clear");
        (void)resources.Lost();
        Check(SetWindowPos(frame.window,nullptr,0,0,240,180,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"hidden reset window resize");
        struct ForwarderScope {
            IDirect3DDevice9* prior=_RwD3DDevice;
            explicit ForwarderScope(IDirect3DDevice9* proxy){_RwD3DDevice=proxy;}
            ~ForwarderScope(){_RwD3DDevice=prior;}
        } forwarded(&probe);
        Check(RwCameraClear(main.camera,&clear,rwCAMERACLEARIMAGE)!=nullptr && probe.resets==1u,"actual SDK Reset restores camera resources");
        resources.Restored();
        Check(render()==baseline,"shader and font numerical output survives actual SDK reset");
        Check(probe.resets==1u,"render after restore does not repeat the SDK Reset");
        std::cout<<"Device reset evidence: actual_resets="<<probe.resets<<" equal_gpu_bytes="<<baseline.size()
            <<" fonts="<<fonts.FontCount()<<" controlled_losses="<<losses<<" controlled_restores="<<restores<<'\n';
        // Optional Combat notifications consume a real owner publication, and
        // must not initialize its empty handler catalog as a side effect.
        pal4::NativeScriptEventRouter router;
        pal4::NativeCombatActorManagerImage actors;
        pal4::NativeCombatActorManagerOwner actor_owner(actors,combat,effects,router,
            [](std::uint32_t)->pal4::NativeCombatEventActor{throw std::logic_error("device notification must not resolve actors");});
        Check(combat.ActorManagerSlot()==actor_owner.Address(),"actual optional Combat owner publication");
        (void)resources.Lost();resources.Restored();
        Check(effects.CombatScreenEffectHandlerCount()==0u && actor_owner.SubscriptionCount()==10u,
            "notification retains real Combat owner and empty catalog");
        actor_owner.Close();Check(combat.ActorManagerSlot()==0u,"Combat publication retired");
        (void)pal4::ScriptEffectCallbacks::StopCallback(effects.Script());effects.UnbindArena();
        std::cout<<"PASS: real font/MatFX/CG resource callbacks, native HRESULT policy, optional Combat and actual SDK Reset; numerical GPU output retained\n";
    }
    std::cout<<"PASS: original OldTV/Invert/Blur D3DX device notifications, both guards, retained rendering, timed no-op and final cleanup\n";
}
}
int main(int argc,char** argv)try{
    Check(argc==2,"provide original resource root");
    pal4::test::NativeDesktopObservation desktop;
    Run(argv[1]);desktop.Check("CG device notification fixture");return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
