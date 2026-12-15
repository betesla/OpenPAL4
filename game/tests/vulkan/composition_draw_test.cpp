#include "gpu_test_readback.h"
#include "../../render/vulkan/atomic_raster.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../app/sdl/graphics_context.h"
#include "../../app/combat/combat_pointer_geometry.h"
#include "../../ui/rmlui/rmlui_player_views.h"
#include "core/characters/actor_playback.h"
#include "core/scene/arena_source.h"
#include "core/effects/scene_render_queue.h"
#include "core/session/game_session.h"
#include "core/effects/screen_effect.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;
namespace {void Check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}}
int main(int argc,char** argv) try {
    Check(argc==6 || argc==7,"usage: pal4-vulkan-composition-draw-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG [0|2|4]");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=pal4::sdl_game::CreateVulkanGraphicsContext("Vulkan composition readback",320,240,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];
    auto reader=pal4::sdl_game::MakeRmlPlayerUiReader(chapter,{});
    const unsigned requested=argc==7?std::stoul(argv[6]):0;
    unsigned supported=0,actual=0;
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);auto& host=platform.NativeHost();auto& backend=platform.Backend();
    ConfigureMainSamples(backend.device(),requested,[&](unsigned mask,unsigned count){supported=mask;actual=count;});
    platform.BindChapter(chapter);Check(bool(chapter.scene_renderer)&&bool(chapter.prepare_scene_target),"chapter renderer binding");
    chapter.prepare_scene_target(platform.Frames().RenderWidth(),platform.Frames().RenderHeight());
    auto* document=platform.UiContext().LoadDocumentFromMemory(R"rml(<rml><head><style>body{margin:0} div{position:absolute}</style></head><body><div style='left:5px;top:5px;width:20px;height:20px;background-color:#00ff00'/></body></rml>)rml");
    Check(document,"UI document");document->Show();ArenaSource assets(argv[1]);auto scene=assets.ReadOriginalWorld("Q01","Q01");
    auto sceneRenderer=backend.createScene();sceneRenderer->Build(scene);Check(sceneRenderer->stats().triangles>0,"empty original Q01 scene");
    auto actor=assets.ReadOriginalActorResource("gamedata\\PALActor\\101\\","101",{},true);PrepareActorInstanceRoot(actor);
    auto actorRenderer=backend.createActor();actorRenderer->Build(actor);actorRenderer->SetFrustumCallbacks(true);
    ActorPlayback animation(actor,"101",[](auto)->std::optional<std::vector<std::uint8_t>>{return {};},{},false,{},actorRenderer->OriginalAnimationConsumer());
    Check(animation.Select("J08"),"original J08 animation unavailable");const auto bounds=ActorBindSphere(actor);Check(bool(bounds),"actor bounds");
    const float radius=(*bounds)[3];RenderCamera camera;camera.projection=RenderProjection::parallel;
    camera.eye={(*bounds)[0],(*bounds)[1],(*bounds)[2]-radius*3};camera.viewWindow={radius*1.5f,radius*1.125f};camera.farPlane=radius*8;
    auto& device=backend.device();std::string error;Check(device.setCamera(camera,error),error);GpuTestReadback readback(host);readback.Allocate();
    const auto draw=[&](bool drawActor,bool drawUi){Check(device.beginFrame({0,0,0,255},error),error);
        sceneRenderer->Render();if(drawActor){SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;actorRenderer->Render({},options);queue.Flush();}
        if(drawUi)platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});Check(device.endFrame(error),error);readback.Record();
        Check(device.present(error),error);host.WaitIdle();return readback.ReadRgb();};
    const auto sceneOnly=draw(false,false);animation.Seek(0);const auto actorFrame=draw(true,false);const auto composed=draw(true,true);
    std::cout<<"MSAA requested="<<requested<<" supported_mask="<<supported<<" actual="<<actual<<std::endl;
    const unsigned expected=requested==4 && (supported&4)?4:requested>=2 && (supported&2)?2:1;
    Check(actual==expected,"unexpected main target sample count");
    Check(sceneOnly!=actorFrame,"actor produced no visible change over scene");Check(actorFrame!=composed,"UI produced no visible change over scene and actor");
    const auto pixel=(std::size_t(5)*host.extent().width+5)*3;Check(composed[pixel]<10&&composed[pixel+1]>240&&composed[pixel+2]<10,"UI overlay pixel mismatch");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
    platform.Frames().Present();host.WaitIdle();
    const auto edge=pal4::sdl_game::CombatPointerGeometry::MapPointerToResponsiveCanvas(0,120,400,240);
    const auto center=pal4::sdl_game::CombatPointerGeometry::MapPointerToResponsiveCanvas(200,120,400,240);
    Check(edge && (*edge)[0]<0.f && center && std::abs((*center)[0]-.5f)<.001f && std::abs((*center)[1]-.5f)<.001f,"responsive input mapping");
    SDL_SetWindowSize(graphics->Window(),400,240);SDL_PumpEvents();SDL_Event event{};
    while(SDL_PollEvent(&event))platform.Frames().HandleEvent(event);
    platform.Frames().Bind();platform.Frames().BeginFrame();const auto area=ActiveViewport(device);
    Check(area.offset.x==0&&area.offset.y==0&&area.extent.width==400&&area.extent.height==240,"player widescreen viewport");
    platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
    platform.Frames().Present();host.WaitIdle();Check(host.extent().width==400&&host.extent().height==240,"player platform resize");
    GpuTestReadback videoReadback(host);videoReadback.Allocate();platform.Frames().Bind();platform.Frames().BeginFrame();
    const std::vector<std::uint8_t> video{255,0,0,255,255,0,0,255,255,0,0,255,255,0,0,255};platform.DrawVideoFrame(video,2,2);
    Check(device.endFrame(error),error);videoReadback.Record();Check(device.present(error),error);host.WaitIdle();const auto videoPixels=videoReadback.ReadRgb();
    const auto colorAt=[&](unsigned x,unsigned y,unsigned channel){return videoPixels[(std::size_t(y)*400+x)*3+channel];};
    Check(colorAt(200,120,0)>240&&colorAt(200,120,1)<10&&colorAt(200,120,2)<10,"video frame pixel");
    Check(colorAt(10,120,0)<10&&colorAt(10,120,1)<10&&colorAt(10,120,2)<10,"video letterbox pixel");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);
    const auto canvas=platform.Frames().CaptureRgba();platform.Frames().Present();
    Check(canvas.size()==800u*600u*4u && canvas[(300u*800u+400u)*4u]>240 && canvas[0]<10,"logical player capture");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);platform.Frames().RequestCapture();
    Check(device.endFrame(error),error);Check(device.present(error),error);const auto sceneCapture=platform.Frames().CaptureRgba();
    Check(sceneCapture==canvas,"deferred chapter-frame capture");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);
    AtomicRaster depthRaster(host,device,argv[2],argv[3]);depthRaster.Begin();
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    AtomicMesh geometry;
    geometry.vertices={{{-.5f,-.5f,.2f},{0,0},{1,1,1,1}},
                       {{.5f,-.5f,.2f},{0,0},{1,1,1,1}},
                       {{0,.5f,.2f},{0,0},{1,1,1,1}}};
    geometry.indices={0,1,2};geometry.batches={{0,3,{0,0,1,1},nullptr}};
    depthRaster.Draw(geometry,identity);
    unsigned firstSplitCompleted=0;
    SplitFrameForSceneCapture(device,[]{},[&]{++firstSplitCompleted;});
    platform.Frames().RetainSceneFrame();
    for(auto& vertex:geometry.vertices)vertex.position[2]=.8f;
    geometry.batches.front().color={1,1,0,1};
    depthRaster.Draw(geometry,identity); // Reuse the pipeline created for the compatible clear pass.
    platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
    platform.Frames().RequestCapture();
    platform.Frames().Present();
    Check(firstSplitCompleted==1,"multiple split completion was lost");
    const auto composedCapture=platform.Frames().CaptureRgba();
    platform.Frames().Bind();
    const auto cleanCapture=platform.Frames().LatestSceneRgba();
    const auto rgb=[](const auto& data,unsigned x,unsigned y){
        const auto i=(std::size_t(y)*800+x)*4;
        return std::array<std::uint8_t,3>{data.at(i),data.at(i+1),data.at(i+2)};
    };
    Check(rgb(cleanCapture,20,20)==std::array<std::uint8_t,3>{0,0,0} &&
          rgb(composedCapture,20,20)==std::array<std::uint8_t,3>{0,255,0},
          "retained Scene capture incorrectly includes later RmlUi pixels");
    Check(rgb(cleanCapture,400,300)==std::array<std::uint8_t,3>{0,0,255} &&
          rgb(composedCapture,400,300)==std::array<std::uint8_t,3>{0,0,255},
          "resumed Vulkan pass lost the scene depth or color");
    for(const std::uint8_t red:{32,96,160}){
        Check(device.beginFrame({red,0,0,255},error),error);
        platform.Frames().RetainSceneFrame();
        platform.Frames().Present();
        const auto retained=platform.Frames().LatestSceneRgba();
        Check(rgb(retained,400,300)==std::array<std::uint8_t,3>{red,0,0} &&
              platform.Frames().LatestSceneRgba()==retained,"retained capture reused stale pixels");
    }
    const auto retainedBackground=platform.Frames().LatestSceneRgba();
    platform.Frames().Bind();platform.Frames().BeginFrame();
    platform.DrawSceneBackground(retainedBackground);
    platform.Frames().RequestCapture();platform.Frames().Present();
    const auto widescreenBackground=platform.Frames().CaptureRgba();
    Check(rgb(widescreenBackground,10,300)==std::array<std::uint8_t,3>{160,0,0} &&
          rgb(widescreenBackground,790,300)==std::array<std::uint8_t,3>{160,0,0},
          "retained scene background must fill the widescreen viewport");
    const auto fadePixel=[&](float alpha){
        Check(device.beginFrame({255,0,0,255},error),error);
        ScreenFadeState fade;
        fade.active=1;
        fade.alpha=alpha;
        platform.DrawScreenFade(fade);
        platform.Frames().RequestCapture();
        platform.Frames().Present();
        return rgb(platform.Frames().CaptureRgba(),400,300);
    };
    Check(fadePixel(255)==std::array<std::uint8_t,3>{0,0,0},"black fade did not cover the starting frame");
    const auto partial=fadePixel(128);
    Check(partial[0]>100 && partial[0]<220 && !partial[1] && !partial[2],"black fade did not blend with the scene");
    Check(fadePixel(0)==std::array<std::uint8_t,3>{255,0,0},"completed fade did not reveal the scene");
    std::cout<<"Original Q01, animated 101/J08 and RmlUi composed in one Vulkan frame\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
