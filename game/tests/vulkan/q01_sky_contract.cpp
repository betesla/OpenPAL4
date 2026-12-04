#include "../../render/vulkan/atomic_submission.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include "../../render/vulkan/vulkan_scene_renderer.h"
#include "core/scene/arena_source.h"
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
 Check(maxNone>0,"Q01 sky produced no pixels even without culling");Check(maxCull>0,"Q01 sky production culling produced no pixels");std::cout<<"Q01 sky max clockwise="<<maxCull<<" no-cull="<<maxNone<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
