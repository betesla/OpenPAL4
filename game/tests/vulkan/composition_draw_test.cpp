#include "gpu_test_readback.h"
#include "../../render/vulkan/scene_resolution.h"
#include "../../render/vulkan/atomic_raster.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_frame_capture.h"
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
    const bool tablet=argc==8 && std::string(argv[7])=="--tablet";
    Check(argc==6 || argc==7 || tablet,"usage: pal4-vulkan-composition-draw-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG [0|2|4 [--tablet]]");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=pal4::sdl_game::CreateVulkanGraphicsContext("Vulkan composition readback",320,240,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];
    auto reader=pal4::sdl_game::MakeRmlPlayerUiReader(chapter,{});
    const unsigned requested=argc>=7?std::stoul(argv[6]):0;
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
    unsigned scale=0;
    ConfigureRenderScale(device,100,[&](unsigned applied,VkExtent2D,VkExtent2D){scale=applied;});
    const auto checkScale=[&](unsigned percent){
        Check(scale==100 || (CanUpscale(host) && scale==percent),"invalid effective render scale");
        const auto size=SceneExtent(host.extent(),scale);
        Check(ActiveExtent(device).width==size.width && ActiveExtent(device).height==size.height,"wrong effective scene size");
        if(scale!=percent)std::cout<<"requested="<<percent<<" native fallback: "
            <<(CanUpscale(host)?"scratch allocation":"unsupported upscale")<<std::endl;
    };
    const auto draw=[&](bool drawActor,bool drawUi,unsigned percent=100){Check(device.beginFrame({0,0,0,255},error),error);
        checkScale(percent);
        Check(ProjectionViewport(device).extent.width==host.extent().width,"scene scale changed projection");
        sceneRenderer->Render();if(drawActor){SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;actorRenderer->Render({},options);queue.Flush();}
        if(drawUi){
            platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
            Check(ActiveExtent(device).width==host.extent().width,"UI stayed at scene resolution");
        }
        Check(device.endFrame(error),error);readback.Record();
        Check(device.present(error),error);host.WaitIdle();return readback.ReadRgb();};
    const auto sceneOnly=draw(false,false);animation.Seek(0);const auto actorFrame=draw(true,false);const auto composed=draw(true,true);
    std::cout<<"MSAA requested="<<requested<<" supported_mask="<<supported<<" actual="<<actual<<std::endl;
    const unsigned expected=requested==4 && (supported&4)?4:requested>=2 && (supported&2)?2:1;
    Check(actual==expected,"unexpected main target sample count");
    Check(sceneOnly!=actorFrame,"actor produced no visible change over scene");Check(actorFrame!=composed,"UI produced no visible change over scene and actor");
    const auto pixel=(std::size_t(5)*host.extent().width+5)*3;Check(composed[pixel]<10&&composed[pixel+1]>240&&composed[pixel+2]<10,"UI overlay pixel mismatch");
    static_assert(SceneExtent({2732,2048},50).width==1366 && SceneExtent({2732,2048},50).height==1024);
    for(auto percent:pal4::RenderScaleLevels){
        scale=0; // A new request must report its actual scale, including fallback.
        ConfigureRenderScale(device,percent);
        const auto bare=draw(true,false,percent),hud=draw(true,true,percent);
        Check(bare.size()==composed.size() && bare!=hud,"scaled frame lost scene or HUD");
        // Check the exact native-pixel edges of the 5..24 px CSS rectangle.
        for(unsigned y=5;y<25;++y)for(unsigned x=5;x<25;++x)
            for(unsigned c=0;c<3;++c)Check(hud[(y*320+x)*3+c]==composed[(y*320+x)*3+c],"scaled HUD edge");
        for(unsigned x:{4u,25u})for(unsigned c=0;c<3;++c)
            Check(hud[(12*320+x)*3+c]==bare[(12*320+x)*3+c],"HUD bled into scene after upscale");
        Check(scale==100 ? bare==actorFrame : bare!=actorFrame,"scale not applied or native path not restored");
        std::cout<<"render_scale_percent="<<scale<<" scene="<<SceneExtent(host.extent(),scale).width
                 <<"x"<<SceneExtent(host.extent(),scale).height<<" HUD=320x240 verified"<<std::endl;
    }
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
    // Continue through video, split captures, depth and fades at half scene resolution.
    ConfigureRenderScale(device,50);
    GpuTestReadback videoReadback(host);videoReadback.Allocate();platform.Frames().Bind();platform.Frames().BeginFrame();
    checkScale(50);
    const std::vector<std::uint8_t> video{255,0,0,255,255,0,0,255,255,0,0,255,255,0,0,255};platform.DrawVideoFrame(video,2,2);
    Check(device.endFrame(error),error);videoReadback.Record();Check(device.present(error),error);host.WaitIdle();const auto videoPixels=videoReadback.ReadRgb();
    const auto colorAt=[&](unsigned x,unsigned y,unsigned channel){return videoPixels[(std::size_t(y)*400+x)*3+channel];};
    Check(colorAt(200,120,0)>240&&colorAt(200,120,1)<10&&colorAt(200,120,2)<10,"video frame pixel");
    Check(colorAt(10,120,0)<10&&colorAt(10,120,1)<10&&colorAt(10,120,2)<10,"video letterbox pixel");
    AtomicRaster depthRaster(host,device,argv[2],argv[3]);
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    AtomicMesh geometry;
    geometry.vertices={{{-.5f,-.5f,.2f},{0,0},{1,1,1,1}},
                       {{.5f,-.5f,.2f},{0,0},{1,1,1,1}},
                       {{0,.5f,.2f},{0,0},{1,1,1,1}}};
    geometry.indices={0,1,2};geometry.batches={{0,3,{0,0,1,1},nullptr}};
    // Terminal capture without a UI pass must crop the *expanded* 4:3 viewport.
    SetMainAspect4x3(device,true);
    const auto drawCenteredScene=[&]{
        Check(device.beginFrame({0,0,0,255},error),error);
        checkScale(50);
        depthRaster.Begin();depthRaster.Draw(geometry,identity);
    };
    drawCenteredScene();
    Check(device.endFrame(error),error);videoReadback.Record();Check(device.present(error),error);host.WaitIdle();
    const auto centered=videoReadback.ReadRgb();
    drawCenteredScene();
    const auto terminal=CaptureAndPresent(host,device,320,240);
    SetMainAspect4x3(device,false);
    Check(terminal.size()==320u*240u*4u && terminal[(120*320+160)*4+2]==255,"terminal capture lost centered triangle");
    for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x)for(unsigned c=0;c<3;++c)
        Check(terminal[(y*320+x)*4+c]==centered[(y*400+40+x)*3+c],"terminal capture viewport mismatch");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);
    const auto canvas=platform.Frames().CaptureRgba();platform.Frames().Present();
    Check(canvas.size()==800u*600u*4u && canvas[(300u*800u+400u)*4u]>240 && canvas[0]<10,"logical player capture");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);platform.Frames().RequestCapture();
    Check(device.endFrame(error),error);Check(device.present(error),error);const auto sceneCapture=platform.Frames().CaptureRgba();
    Check(sceneCapture==canvas,"deferred chapter-frame capture");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.DrawVideoFrame(video,2,2);
    depthRaster.Begin();
    depthRaster.Draw(geometry,identity);
    unsigned firstSplitCompleted=0;
    SplitFrameForSceneCapture(device,[]{},[&]{++firstSplitCompleted;});
    Check(platform.Frames().RetainSceneFrame(),"retain scene before HUD");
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
        Check(platform.Frames().RetainSceneFrame(),"reuse retained scene while cycling");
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
#ifdef PAL4_TEST_GPU_SCENE_CAPTURE
    ConfigureRenderScale(device,100);
    if(actual==1){
        SDL_SetWindowSize(graphics->Window(),1280,720);SDL_PumpEvents();
        while(SDL_PollEvent(&event))platform.Frames().HandleEvent(event);
        // Retire both old-size capture slots and check repeated native-size captures.
        for(int i=0;i<2;++i){
            Check(device.beginFrame({1,2,3,255},error),error);
            Check(platform.Frames().RetainSceneFrame(),"allocate resized retained image");
            platform.Frames().Present();
        }
        for(bool combat:{false,true})for(int frame=0;frame<4;++frame){
            Check(device.beginFrame({192,0,0,255},error),error);
            const auto active=ActiveViewport(device),projection=ProjectionViewport(device);
            Check(active.extent.width==1280 && active.extent.height==720 &&
                  projection.extent.width==1280 && projection.extent.height==720,
                  "scene and projection must stay at native 720p");
            depthRaster.Begin();
            geometry.batches.front().color={0,0,1,1};
            depthRaster.Draw(geometry,identity);
            auto drawUi=[&]{
                Check(ActiveViewport(device).extent.height==720,"HUD is not native 720p");
                platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
            };
            if(combat)drawUi();
            Check(platform.Frames().RetainSceneFrame(),"retain native scene");
            if(!combat)drawUi();
            platform.Frames().RequestCapture();platform.Frames().Present();
            const auto finalFrame=platform.Frames().CaptureRgba();
            // The menu may request the previous scene while already drawing
            // its own pass. Readback must not submit the active command buffer.
            Check(device.beginFrame({0,0,0,255},error),error);
            const auto scene=platform.Frames().LatestSceneRgba();
            platform.Frames().Present();
            const std::array<std::uint8_t,3> blue{0,0,255},red{192,0,0},green{0,255,0};
            Check(rgb(scene,400,300)==blue && rgb(finalFrame,400,300)==blue,"native scene geometry");
            // (10,12) in the logical capture samples (16,14) on the
            // 1280x720 target, inside the document's 5..25 px rectangle.
            Check(rgb(finalFrame,10,12)==green,"native HUD pixel");
            Check(rgb(scene,10,12)==(combat?green:red),"native retained scene UI ordering");
            Check(rgb(scene,799,599)==red && rgb(finalFrame,799,599)==red,"native scene edge");
        }
        std::cout<<"GPU retained field and combat scenes, native HUD and in-pass menu readback passed\n";
    }
#endif
    // Opt-in: small CI desktops and software renderers need not allocate a tablet surface.
    if(tablet){
        SDL_SetWindowSize(graphics->Window(),2732,2048);SDL_PumpEvents();
        while(SDL_PollEvent(&event))platform.Frames().HandleEvent(event);
        ConfigureRenderScale(device,50);
        platform.Frames().Bind();platform.Frames().BeginFrame();
        checkScale(50);
        const auto tabletScene=ActiveExtent(device);
        sceneRenderer->Render();
        platform.UiFrames().Draw([&]{platform.UiContext().Update();platform.UiContext().Render();});
        Check(ActiveExtent(device).width==2732 && ActiveExtent(device).height==2048,"tablet native UI size");
        platform.Frames().Present();host.WaitIdle();
        std::cout<<"render_scale_percent="<<scale<<" scene="<<tabletScene.width<<"x"<<tabletScene.height<<" HUD=2732x2048 verified"<<std::endl;
    }
    std::cout<<"Original Q01, animated 101/J08 and RmlUi composed in one Vulkan frame\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
