#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "core/scene/arena_source.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace pal4::vulkan;using namespace pal4::portable;
namespace {void Check(bool ok,const std::string& m){if(!ok)throw std::runtime_error(m);}}
int main(int argc,char** argv)try{
    Check(argc==4 || argc==6,"usage: combat-scene-benchmark GAME_DATA VERT_SPV FRAG_SPV [WORLD SCENE]");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("Combat Vulkan benchmark",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());auto host=CreateSdlHost(window.get());auto backend=CreateVulkanBackend(*host,argv[2],argv[3]);
    const std::string world=argc==6?argv[4]:"CombatWorld",area=argc==6?argv[5]:"M01";
    ArenaSource source(argv[1]);const auto scene=source.ReadOriginalWorld(world,area);auto renderer=backend->createScene();renderer->Build(scene);
    Check(renderer->stats().source_draws>0,"scene has no draws");RenderCamera camera;float radius=1.f;
    for(unsigned i=0;i<3;++i){camera.eye[i]=(scene.maximum[i]+scene.minimum[i])*.5f;radius=std::max(radius,scene.maximum[i]-scene.minimum[i]);}
    camera.eye[2]-=radius*1.5f;camera.farPlane=radius*4.f;camera.viewWindow={.85f,.65f};std::string error;
    auto& device=backend->device();Check(device.setCamera(camera,error),error);auto target=backend->createRenderTexture({320,240,RenderTextureFormat::rgba8},error);Check(bool(target),error);
    Check(device.setRenderTarget(target.get(),error),error);SetVulkanAtomicProfiling(*backend,true);
    std::vector<double> times,begins,scenes,submits,atomicBegins,textureTimes,bufferTimes,recordTimes;
    std::uint64_t textureUploads{},textureCacheHits{},bufferUploads{},bufferAllocations{},bufferReuses{},bufferPoolBytes{},drawCalls{};
    for(unsigned frame=0;frame<13;++frame){const auto begin=std::chrono::steady_clock::now();
        Check(device.beginFrame({0,0,0,255},error),error);const auto afterBegin=std::chrono::steady_clock::now();
        renderer->Render();const auto afterScene=std::chrono::steady_clock::now();const auto metrics=VulkanAtomicMetrics(*backend);
        Check(device.endFrame(error),error);Check(device.present(error),error);host->WaitIdle();const auto afterSubmit=std::chrono::steady_clock::now();
        const auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
        if(frame){times.push_back(ms(begin,afterSubmit));begins.push_back(ms(begin,afterBegin));scenes.push_back(ms(afterBegin,afterScene));submits.push_back(ms(afterScene,afterSubmit));
            atomicBegins.push_back(metrics.beginMs);textureTimes.push_back(metrics.textureMs);bufferTimes.push_back(metrics.bufferMs);recordTimes.push_back(metrics.recordMs);
            textureUploads=metrics.textureUploads;textureCacheHits=metrics.textureCacheHits;bufferUploads=metrics.bufferUploads;bufferAllocations=metrics.bufferAllocations;bufferReuses=metrics.bufferReuses;bufferPoolBytes=metrics.bufferPoolBytes;drawCalls=metrics.drawCalls;}}
    Check(device.setRenderTarget(nullptr,error),error);const auto image=target->CapturePixels();std::uint64_t hash=14695981039346656037ull;
    for(auto byte:image.rgba)hash=(hash^byte)*1099511628211ull;
    const auto median=[](auto& values){std::sort(values.begin(),values.end());return (values[5]+values[6])*.5;};
    const auto total=median(times),beginMedian=median(begins),sceneMedian=median(scenes),submitMedian=median(submits);
    std::cout<<world<<"/"<<area<<" draws="<<renderer->stats().source_draws<<" measured_frames="<<times.size()<<" median_ms="<<total
        <<" begin_ms="<<beginMedian<<" scene_ms="<<sceneMedian<<" submit_wait_ms="<<submitMedian
        <<" atomic_begin_ms="<<median(atomicBegins)<<" record_ms="<<median(recordTimes)<<" texture_ms="<<median(textureTimes)
        <<" buffer_ms="<<median(bufferTimes)<<" texture_uploads="<<textureUploads<<" buffer_uploads="<<bufferUploads
        <<" texture_cache_hits="<<textureCacheHits<<" buffer_allocations="<<bufferAllocations<<" buffer_reuses="<<bufferReuses<<" buffer_pool_bytes="<<bufferPoolBytes<<" atomic_draws="<<drawCalls
        <<" rgba_fnv="<<std::hex<<hash<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
