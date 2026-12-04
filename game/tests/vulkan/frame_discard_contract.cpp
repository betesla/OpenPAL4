#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include <SDL.h>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace pal4::vulkan;
using namespace pal4::portable;
namespace {void Check(bool b,const std::string& e){if(!b)throw std::runtime_error(e);}}
int main() try {
 SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
 std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("Vulkan discard",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);Check(bool(window),SDL_GetError());
 auto host=CreateSdlHost(window.get());auto device=CreateRenderDevice(*host);std::string e;
 for(unsigned i=0;i<3;++i){Check(device->beginFrame({255,0,0,255},e),e);Check(device->endFrame(e),e);Check(device->discardCompletedFrame(e),e);Check(device->beginFrame({0,0,255,255},e),e);Check(device->endFrame(e),e);Check(device->present(e),e);}
 auto target=CreateVulkanRenderTexture(*host,*device,{32,32,RenderTextureFormat::rgba8},e);Check(bool(target),e);Check(device->setRenderTarget(target.get(),e),e);
 Check(device->beginFrame({0,255,0,255},e),e);Check(device->endFrame(e),e);Check(device->present(e),e);Check(device->setRenderTarget(nullptr,e),e);const auto before=target->CapturePixels();
 Check(device->setRenderTarget(target.get(),e),e);Check(device->beginFrame({255,0,0,255},e),e);Check(device->endFrame(e),e);Check(device->discardCompletedFrame(e),e);Check(device->setRenderTarget(nullptr,e),e);Check(target->CapturePixels()==before,"discard changed offscreen pixels");
 Check(device->setRenderTarget(target.get(),e),e);Check(device->beginFrame({0,0,255,255},e),e);Check(device->endFrame(e),e);Check(device->present(e),e);Check(device->setRenderTarget(nullptr,e),e);Check(target->CapturePixels()!=before,"offscreen frame after discard did not render");
 std::cout<<"swapchain and offscreen discard contract passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
