#include "../../render/vulkan/vulkan_cg.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "gpu_test_readback.h"
#include "core/effects/render_backend.h"
#include <SDL.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace pal4::vulkan;
namespace {void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv)try{
    Check(argc==5,"usage: chapter-cg-contract VERT_SPV FRAG_SPV OLDTV_SPV GAME_DATA");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("Scene CG contract",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());auto host=CreateSdlHost(window.get());auto backend=CreateVulkanBackend(*host,argv[1],argv[2]);auto& device=backend->device();
    auto cg=CreateVulkanChapterCg(*host,*backend,[root=std::filesystem::path(argv[4])]{return root;},argv[1],argv[3]);
    cg->Play(11);Check(cg->Active(),"Scene CG not active");GpuTestReadback capture(*host);capture.Allocate();std::string error;
    if(!device.beginFrame({255,0,0,255},error))throw std::runtime_error(error);cg->Render();
    unsigned secondDone=0;SplitFrameForSceneCapture(device,[]{},[&]{++secondDone;});
    if(!device.endFrame(error))throw std::runtime_error(error);capture.Record();if(!device.present(error))throw std::runtime_error(error);host->WaitIdle();
    const auto pixels=capture.ReadRgb();const auto extent=host->extent();const auto pixel=(std::size_t(extent.height/2)*extent.width+extent.width/2)*3;
    Check(secondDone==1,"post-CG scene capture completion missing");
    Check(pixels[pixel]>=113 && pixels[pixel]<=117 && pixels[pixel+1]>=84 && pixels[pixel+1]<=89 && pixels[pixel+2]>=41 && pixels[pixel+2]<=45,"Scene CG OldTV pixel differs");
    cg->Stop();Check(!cg->Active(),"Scene CG stop failed");cg->Reset();cg.reset();
    std::cout<<"original Scene OldTV and subsequent split passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
