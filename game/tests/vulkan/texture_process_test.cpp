#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::vulkan;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void CheckPixels(const pal4::portable::RenderTexturePixels& actual,
                 const pal4::portable::RenderTexturePixels& expected,const char* message) {
    Check(actual.rgba.size()==expected.rgba.size(),message);
    for(std::size_t i=0;i<actual.rgba.size();++i)
        if(actual.rgba[i]!=expected.rgba[i])
            throw std::runtime_error(std::string(message)+" byte "+std::to_string(i)+
                " actual "+std::to_string(actual.rgba[i])+" expected "+std::to_string(expected.rgba[i]));
}

pal4::portable::RenderTexturePixels SampleOriginal(
    const pal4::portable::RenderTexturePixels& source,int side,float pixelOffset) {
    const auto size=source.options.width;
    auto result=source;
    result.options.width=result.options.height=side;
    result.rgba.resize(static_cast<std::size_t>(side)*side*4);
    const auto wrap=[size](int value){return (value%size+size)%size;};
    const float scale=static_cast<float>(size)/side;
    for(int y=0;y<side;++y)for(int x=0;x<side;++x){
        const auto fx=(x+.5f+pixelOffset)*scale-.5f;
        const auto fy=(y+.5f+pixelOffset)*scale-.5f;
        const auto x0=static_cast<int>(std::floor(fx)),y0=static_cast<int>(std::floor(fy));
        const auto tx=fx-x0,ty=fy-y0;
        for(int channel=0;channel<4;++channel){
            const auto get=[&](int px,int py){return source.rgba[(wrap(py)*size+wrap(px))*4+channel];};
            const auto a=get(x0,y0)*(1-tx)+get(x0+1,y0)*tx;
            const auto b=get(x0,y0+1)*(1-tx)+get(x0+1,y0+1)*tx;
            result.rgba[(y*side+x)*4+channel]=static_cast<std::uint8_t>(std::clamp(std::lround(a*(1-ty)+b*ty),0l,255l));
        }
    }
    return result;
}
}
int main(){SDL_SetMainReady();if(SDL_Init(SDL_INIT_VIDEO)!=0){std::cerr<<SDL_GetError()<<'\n';return 1;}
    SDL_Window* window=SDL_CreateWindow("Vulkan texture process",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_HIDDEN|SDL_WINDOW_VULKAN);
    if(!window){std::cerr<<SDL_GetError()<<'\n';SDL_Quit();return 1;}int status=0;
    try{auto host=CreateSdlHost(window);auto device=CreateRenderDevice(*host);std::string error;
        auto source=CreateVulkanRenderTexture(*host,*device,{4,4,pal4::portable::RenderTextureFormat::rgba8},error);
        auto small=CreateVulkanRenderTexture(*host,*device,{2,2,pal4::portable::RenderTextureFormat::rgba8},error);
        auto auxiliary=CreateVulkanRenderTexture(*host,*device,{2,2,pal4::portable::RenderTextureFormat::rgba8},error);
        Check(source&&small&&auxiliary,"create textures");pal4::portable::RenderTexturePixels pixels;pixels.options=source->options();pixels.rgba.resize(4*4*4);
        for(int y=0;y<4;++y)for(int x=0;x<4;++x){const auto i=(y*4+x)*4;pixels.rgba[i]=std::uint8_t(x*40);pixels.rgba[i+1]=std::uint8_t(y*40);pixels.rgba[i+3]=255;}
        source->RestorePixels(pixels);Check(device->downsampleTexture(*small,*source,error),error.c_str());const auto down=small->CapturePixels();
        Check(down.rgba.size()==16 && down.rgba[0]==20 && down.rgba[1]==20 && down.rgba[4]==100 && down.rgba[5]==20,"downsample D3D9 sample centers");
        auto pattern=down;for(unsigned i=0;i<4;++i)pattern.rgba[i*4]=std::uint8_t(i*50);small->RestorePixels(pattern);
        Check(device->filterTexture(*small,*auxiliary,1,error),error.c_str());const auto filtered=small->CapturePixels();
        Check(filtered.rgba.size()==16 && filtered.rgba[0]==75 && filtered.rgba[4]==75 && filtered.rgba[8]==75 && filtered.rgba[12]==75,"filter must blur at the original sample centers");
        Check(!device->downsampleTexture(*small,*small,error),"same texture was accepted");
        auto odd=CreateVulkanRenderTexture(*host,*device,{3,3,pal4::portable::RenderTextureFormat::rgba8},error);
        auto oddAux=CreateVulkanRenderTexture(*host,*device,{3,3,pal4::portable::RenderTextureFormat::rgba8},error);
        Check(odd&&oddAux,"create odd-size filter textures");
        Check(!device->filterTexture(*odd,*oddAux,1,error),"uninitialized compute source was accepted");
        Check(device->filterTexture(*odd,*oddAux,0,error),"zero iterations must be inert");
        Check(!static_cast<VulkanRenderTexture*>(oddAux.get())->hasColorContents(),"zero-iteration filter modified auxiliary");
        for(std::size_t i=0;i<pixels.rgba.size();++i)pixels.rgba[i]=static_cast<std::uint8_t>((i*73+29)%256);
        source->RestorePixels(pixels);
        auto expected=SampleOriginal(pixels,3,0);
        Check(device->downsampleTexture(*odd,*source,error),error.c_str());
        Check(odd->CapturePixels().rgba==expected.rgba,"non-power-of-two downsample changed original rounding/wrap");
        pal4::portable::RenderTexturePixels expectedAux;
        for(unsigned i=0;i<3;++i){
            expectedAux=SampleOriginal(expected,3,.5f);
            expected=SampleOriginal(expectedAux,3,-.5f);
        }
        Check(device->filterTexture(*odd,*oddAux,3,error),error.c_str());
        CheckPixels(odd->CapturePixels(),expected,"compute ping-pong first texture");
        CheckPixels(oddAux->CapturePixels(),expectedAux,"compute ping-pong second texture");
        // Several complete wraps of the compute ring, with no readback or
        // shared graphics-fence wait between submissions.
        for(unsigned batch=0;batch<19;++batch){
            Check(device->downsampleTexture(*odd,*source,error),error.c_str());
            Check(device->filterTexture(*odd,*oddAux,2,error),error.c_str());
        }
        expected=SampleOriginal(pixels,3,0);
        for(unsigned i=0;i<2;++i){
            expectedAux=SampleOriginal(expected,3,.5f);
            expected=SampleOriginal(expectedAux,3,-.5f);
        }
        Check(odd->CapturePixels().rgba==expected.rgba && oddAux->CapturePixels().rgba==expectedAux.rgba,
              "queued shadow operations changed output after command and descriptor reuse");
        std::cout<<"Vulkan GPU shadow downsample and wrapping ping-pong passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';status=1;}SDL_DestroyWindow(window);SDL_Quit();return status;}
