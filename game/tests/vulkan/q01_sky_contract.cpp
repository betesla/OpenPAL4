#include "../../render/vulkan/atomic_submission.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include "../../render/vulkan/vulkan_scene_renderer.h"
#include "core/scene/arena_source.h"
#include "core/effects/scene_render_queue.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace pal4::vulkan;
using namespace pal4::portable;
namespace {
void Check(bool v,const std::string& e){if(!v)throw std::runtime_error(e);}
struct Engine{~Engine(){if(rw::Engine::state==rw::Engine::Started)rw::Engine::stop();if(rw::Engine::state==rw::Engine::Opened)rw::Engine::close();if(rw::Engine::state==rw::Engine::Initialized)rw::Engine::term();}};
}
int main(int argc,char** argv)try{
 Check(argc==4,"usage: q01-sky-contract GAMEDATA VERT_SPV FRAG_SPV");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
 std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("Q01 sky contract",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);Check(bool(window),SDL_GetError());
 auto host=CreateSdlHost(window.get());auto device=CreateRenderDevice(*host);AtomicRaster raster(*host,*device,argv[2],argv[3]);AtomicSubmission submission(raster,*device);Engine engine;
 Check(rw::Engine::init(),"librw init");rw::registerMeshPlugin();rw::registerHAnimPlugin();rw::registerSkinPlugin();rw::registerMatFXPlugin();rw::registerUVAnimPlugin();rw::registerUserDataPlugin();auto params=MakeLibrwVulkanOpenParams(submission.Callback());Check(rw::Engine::open(&params),"librw open");Check(rw::Engine::start(),"librw start");
 ArenaSource source(argv[1]);auto sky=source.ReadOriginalEnvironment("Q01","Q01","sky");Check(bool(sky.dff_source) && !sky.vertices.empty(),"Q01 original sky geometry missing");auto renderer=CreateVulkanSceneRenderer();renderer->Build(sky);Check(renderer->stats().native_dff && renderer->stats().triangles,"Q01 sky DFF not built");
 std::string error;auto target=CreateVulkanRenderTexture(*host,*device,{160,120,RenderTextureFormat::rgba8},error);Check(bool(target),error);
 RenderCamera camera;float extent=1;for(unsigned i=0;i<3;++i){camera.eye[i]=(sky.minimum[i]+sky.maximum[i])*.5f;extent=std::max(extent,sky.maximum[i]-sky.minimum[i]);}camera.nearPlane=.01f;camera.farPlane=extent*4;camera.viewWindow={1,.75f};
 const std::array<std::array<float,3>,4> directions{{{0,0,1},{1,0,0},{0,0,-1},{-1,0,0}}};const std::array<std::array<float,3>,4> rights{{{1,0,0},{0,0,-1},{-1,0,0},{0,0,1}}};std::size_t maxCull=0,maxNone=0;
 for(unsigned i=0;i<4;++i){camera.at=directions[i];camera.right=rights[i];Check(device->setCamera(camera,error),error);for(auto culling:{SceneCulling::clockwise,SceneCulling::none}){Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);SceneRenderOptions options;options.sky=true;options.culling=culling;renderer->Render({},options);Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);const auto image=target->CapturePixels();std::size_t count=0;for(std::size_t j=0;j+3<image.rgba.size();j+=4)if(image.rgba[j]||image.rgba[j+1]||image.rgba[j+2])++count;if(culling==SceneCulling::none)maxNone=std::max(maxNone,count);else maxCull=std::max(maxCull,count);}}
 Check(maxNone>0,"Q01 sky produced no pixels even without culling");Check(maxCull>0,"Q01 sky production culling produced no pixels");std::cout<<"Q01 sky max clockwise="<<maxCull<<" no-cull="<<maxNone<<"\n";
 // The outdoor leaves are native clip DFF, not BSP. Compare the scene order
 // against an opaque stand-in at the player's depth drawn before the foliage.
 auto foliage=CreateVulkanSceneRenderer();
 foliage->Build(source.ReadOriginalEnvironment("Q01","Q01","clip"));
 Check(foliage->stats().native_dff && foliage->stats().alpha_textures,"missing Q01 foliage");
 auto marker=CreateVulkanSceneRenderer();
 unsigned different=0,oldLeak=0,newLeak=0,markerPixels=0;
 for(float angle:{79.f,244.f}){
    const float yaw=angle*.01745329252f,pitch=26.f*.01745329252f;
    camera.at={std::sin(yaw)*std::cos(pitch),-std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
    camera.right={std::cos(yaw),0,-std::sin(yaw)};
    camera.up={std::sin(yaw)*std::sin(pitch),std::cos(pitch),std::cos(yaw)*std::sin(pitch)};
    camera.nearPlane=5;camera.farPlane=44700;camera.viewWindow={.5f,.375f};
    const std::array<float,3> center{-537.56f,132.248f,-247.15f};
    for(unsigned i=0;i<3;++i)camera.eye[i]=center[i]-538*camera.at[i];
    Scene panel;
    for(int corner:{0,1,2,2,1,3}){
        Vertex v{{},{},{},{1,1,1,1}};
        for(unsigned i=0;i<3;++i)
            v.position[i]=center[i]+(corner&1?45:-45)*camera.right[i]+(corner&2?85:-85)*camera.up[i];
        panel.vertices.push_back(v);
    }
    panel.draws.push_back({0,6,-1,-1,{1,0,0,1}});
    marker->Build(panel);
    Check(device->setCamera(camera,error),error);
    auto draw=[&](bool markerFirst,bool sorted,std::uint8_t backgroundBlue){
        Check(device->setRenderTarget(target.get(),error),error);
        Check(device->beginFrame({0,0,backgroundBlue,255},error),error);
        SceneRenderQueue queue;
        SceneRenderOptions options;
        options.alpha_queue=&queue;
        if(sorted)options.world_alpha_sort_eye=camera.eye;
        options.alpha_cutoff=0;options.culling=SceneCulling::clockwise;
        if(markerFirst)marker->Render();
        foliage->Render({},options);
        if(!markerFirst)marker->Render();
        queue.Flush();
        Check(device->endFrame(error),error);Check(device->present(error),error);
        Check(device->setRenderTarget(nullptr,error),error);
        return target->CapturePixels().rgba;
    };
    // Inside an opaque silhouette, changing the clear color cannot affect a
    // covered pixel. Reproduce the unsorted case as a non-vacuous control.
    const auto oldBlack=draw(false,false,0),oldBlue=draw(false,false,255);
    const auto reference=draw(true,true,255),actual=draw(false,true,255),black=draw(false,true,0);
    for(unsigned y=36;y<84;++y)for(unsigned x=68;x<92;++x){
        const auto j=4*(y*160+x);
        if(reference[j]>240 && reference[j+1]<10)++markerPixels;
        if(std::abs(int(oldBlack[j+2])-oldBlue[j+2])>2)++oldLeak;
        if(std::abs(int(black[j+2])-actual[j+2])>2)++newLeak;
        if(std::abs(int(reference[j])-actual[j])>2 || std::abs(int(reference[j+2])-actual[j+2])>2)++different;
    }
 }
 std::cout<<"Q01 clip marker="<<markerPixels<<" leaked background="<<oldLeak<<" -> "<<newLeak
          <<" order-dependent pixels="<<different<<'\n';
 Check(markerPixels && oldLeak>10,"Q01 foliage did not exercise the marker edge");
 Check(!newLeak,"Q01 background leaked through the marker");
 Check(!different,"Q01 foliage retained background instead of the actor");
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
