#include "core/characters/native_player_display.h"
#include "ui/game/native_ui_world_camera.h"
#include "core/resources/binary_xml_config.h"
#include "../support/native_cegui_frame_session.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <d3d9.h>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
thread_local pal4::NativePlayerDisplay* active_display{};
thread_local WNDPROC previous_procedure{};
LRESULT CALLBACK DisplayProcedure(HWND window,UINT message,WPARAM wparam,LPARAM lparam){
    if(active_display&&active_display->HandleWindowMessage(message,static_cast<std::uintptr_t>(lparam)))return 0;
    return CallWindowProcW(previous_procedure,window,message,wparam,lparam);
}
struct DisplayMessages {
    HWND window;
    DisplayMessages(HWND w,pal4::NativePlayerDisplay& display):window(w){
        active_display=&display;
        previous_procedure=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&DisplayProcedure)));
        Check(previous_procedure!=nullptr,"display fixture message binding");
    }
    ~DisplayMessages(){SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previous_procedure));active_display=nullptr;}
};
void DrawAfterApply(RwCamera* camera){
    Check(RwCameraBeginUpdate(camera)!=nullptr,"post-switch camera begin");
    auto* device=static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
    struct Vertex {float x,y,z,rhw;DWORD color;};
    const Vertex triangle[]{{10,10,0,1,0xffffffff},{40,10,0,1,0xffffffff},{10,40,0,1,0xffffffff}};
    device->SetVertexShader(nullptr);device->SetPixelShader(nullptr);device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
    device->SetRenderState(D3DRS_ZENABLE,FALSE);device->SetTexture(0,nullptr);
    const auto drawn=device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,triangle,sizeof(Vertex));
    Check(RwCameraEndUpdate(camera)!=nullptr,"post-switch camera end");
    Check(RwCameraShowRaster(camera,nullptr,0)!=nullptr,"post-switch present");
    Check(SUCCEEDED(drawn),"actual D3D9 draw failed after display transaction");
}
std::vector<char> Bytes(const std::filesystem::path& path){std::ifstream input(path,std::ios::binary);return {std::istreambuf_iterator<char>(input),{}};}
void Run(const std::filesystem::path& output){
    std::filesystem::create_directories(output);const auto config=output/"config.cfg";
    pal4::BinaryXmlNode root{"config"};root.attributes={{"width",1u,std::int32_t(800)},{"height",1u,std::int32_t(600)},
        {"fullscreen",1u,std::int32_t(0)},{"sync",1u,std::int32_t(1)},{"keep-original-value",1u,std::int32_t(73)}};
    const auto serialized=pal4::BinaryXmlConfig::Serialize(root);Check(serialized.has_value(),"display fixture config");
    {std::ofstream file(config,std::ios::binary);file.write(reinterpret_cast<const char*>(serialized->data()),serialized->size());}
    pal4::test::NativeFrameSession frame;Check(frame.Start(32,32),"display test engine startup");
    RECT client{0,0,800,600};Check(AdjustWindowRect(&client,WS_OVERLAPPEDWINDOW,FALSE)!=FALSE,"display fixture frame");
    Check(SetWindowPos(frame.window,nullptr,0,0,client.right-client.left,client.bottom-client.top,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER)!=FALSE,"display fixture client");
    pal4::NativeUiWorldCamera display;Check(display.Open(nullptr,800,600,true),"display fixture camera");
    Check(RwCameraBeginUpdate(display.Camera())&&RwCameraEndUpdate(display.Camera()),"display fixture backbuffer");
    const auto identity=display.Camera();
    const std::vector<pal4::NativeDisplayCamera> cameras{{identity,[&](RwRaster* color,RwRaster* depth,float,float){display.AdoptDisplayRasters(color,depth);}}};
    pal4::NativePlayerDisplay settings(reinterpret_cast<std::uintptr_t>(frame.window),config);
    DisplayMessages messages(frame.window,settings);
    auto desired=settings.Current();desired.width=1280;desired.height=800;desired.vsync=false;
    unsigned lost{},restored{};const pal4::NativeDisplayDeviceHooks hooks{[&]{++lost;},[&]{++restored;}};
    const auto applied=settings.Apply(desired,cameras,hooks);
    if(!applied.success)std::cerr<<"windowed apply: "<<applied.message<<'\n';
    Check(applied.success&&!applied.recovery_failed&&applied.actual==desired,"windowed live apply");
    Check(display.Camera()==identity&&RwRasterGetWidth(display.ColorRaster())==1280&&RwRasterGetHeight(display.ColorRaster())==800,"live camera identity and actual raster size");
    Check(!IsWindowVisible(frame.window)&&lost==1&&restored==1,"hidden fixture or reset lifecycle changed");
    Check(settings.Saved()==desired,"accepted display values were not persisted");
    DrawAfterApply(display.Camera());
    auto desktop_resolution=desired;desktop_resolution.width=1920;desktop_resolution.height=1080;
    Check(settings.Apply(desktop_resolution,cameras,hooks).success&&settings.Current()==desktop_resolution,"desktop-sized bordered window client was constrained");
    DrawAfterApply(display.Camera());
    Check(settings.Apply(desired,cameras,hooks).success,"restore after desktop-sized bordered window");
    pal4::BinaryXmlConfig saved;Check(saved.Load(config)&&saved.Root().FindAttribute("keep-original-value")->ToInt(0)==73,"unrelated config attribute changed");
    desired.height=720;
    Check(settings.Apply(desired,cameras,hooks).success&&settings.Current()==desired&&RwRasterGetHeight(display.ColorRaster())==720,"second live resize in the same process");
    desired.height=800;Check(settings.Apply(desired,cameras,hooks).success,"restore accepted test size");
    const auto accepted_bytes=Bytes(config);auto* const accepted_raster=display.ColorRaster();
    auto rejected=desired;rejected.width=1;
    const auto invalid=settings.Apply(rejected,cameras,hooks);
    Check(!invalid.success&&!invalid.recovery_failed&&settings.Current()==desired&&Bytes(config)==accepted_bytes,"invalid mode changed live state or persisted config");
    rejected=desired;rejected.mode=static_cast<pal4::portable::PlayerWindowMode>(99);
    const auto invalid_mode=settings.Apply(rejected,cameras,hooks);
    Check(!invalid_mode.success&&!invalid_mode.recovery_failed&&settings.Current()==desired&&Bytes(config)==accepted_bytes,"invalid window mode changed live state or persisted config");
    unsigned restore_calls{};
    auto rollback=desired;rollback.width=1024;rollback.height=768;
    const auto recovered=settings.Apply(rollback,cameras,{[&]{++lost;},[&]{if(++restore_calls==1)throw std::runtime_error("injected resource restore failure");}});
    Check(!recovered.success&&!recovered.recovery_failed&&settings.Current()==desired&&Bytes(config)==accepted_bytes,"resource failure did not restore previous client and config");
    Check(display.Camera()==identity&&display.ColorRaster()==accepted_raster,"rollback did not restore actual camera attachments");
    DrawAfterApply(display.Camera());
    desired.mode=pal4::portable::PlayerWindowMode::borderless;
    const auto borderless=settings.Apply(desired,cameras,hooks);if(!borderless.success)std::cerr<<"borderless apply: "<<borderless.message<<'\n';Check(borderless.success,"borderless live apply");
    MONITORINFO monitor{sizeof(monitor)};Check(GetMonitorInfoW(MonitorFromWindow(frame.window,MONITOR_DEFAULTTONEAREST),&monitor)!=FALSE,"borderless monitor");
    Check(borderless.actual.width==monitor.rcMonitor.right-monitor.rcMonitor.left&&borderless.actual.height==monitor.rcMonitor.bottom-monitor.rcMonitor.top,"borderless did not report desktop dimensions");
    desired.mode=pal4::portable::PlayerWindowMode::windowed;desired.width=800;desired.height=600;desired.vsync=true;
    Check(settings.Apply(desired,cameras,hooks).success&&settings.Saved()==desired,"return to original windowed display");
    const auto displays=settings.Monitors();
    for(const auto& selected:displays){
        auto target=desired;target.monitor=selected.id;
        const auto moved=settings.Apply(target,cameras,hooks);Check(moved.success&&moved.actual.monitor==selected.id&&settings.Saved()==target,"selected monitor did not receive the actual window");DrawAfterApply(display.Camera());
    }
    Check(settings.Apply(desired,cameras,hooks).success,"restore initial display after monitor checks");
    auto disconnected=desired;disconnected.monitor="missing-monitor";const auto rejected_monitor=settings.Apply(disconnected,cameras,hooks);
    Check(!rejected_monitor.success&&!rejected_monitor.recovery_failed&&settings.Current()==desired,"disconnected monitor changed live state");
    std::ofstream receipt(output/"receipt.json");receipt<<R"({"status":"passed","actual_client_and_backbuffer":true,"actual_camera_rasters":true,"same_camera_identity":true,"windowed_apply":true,"borderless_desktop":true,"invalid_request_unchanged":true,"resource_failure_rollback":true,"atomic_config_persistence":true,"unrelated_config_preserved":true,"exclusive_fullscreen_tested":false,"hidden_window":true})";
}
}
int main(int argc,char** argv)try{Check(argc==2,"usage: native-display-tests OUTPUT");Run(std::filesystem::absolute(argv[1]));std::cout<<"PASS live window/raster/backbuffer, rollback, persistence and borderless display\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
