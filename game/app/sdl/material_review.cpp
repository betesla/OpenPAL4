#include "ui/game/ui_i18n.h"
#include "material_review.h"
#include "launch_options.h"
#include "material_world.h"
#include "material_study.h"
#include "sdl_player_platform.h"
#include "vulkan_frame_capture.h"
#include "vulkan_render_device.h"
#include "core/effects/render_backend.h"
#include <SDL.h>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace pal4::sdl_game {
namespace {
using Study=vulkan::MaterialStudy;
using Mode=Study::Mode;
using Point=std::array<float,3>;
struct View {Point eye,forward;float width;};
struct State {Mode mode;const char* file;const char* label;};
constexpr State states[]{
    {Mode::original,"original","review.original"},
    {Mode::baked,"baked","review.baked"},
    {Mode::flat,"flat","review.flat"},
    {Mode::pbr,"pbr","review.pbr"},
    {Mode::original,"restore","review.restore"}
};
float Dot(Point a,Point b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Point Unit(Point v){
    const auto length=std::sqrt(Dot(v,v));
    if(!std::isfinite(length)||length<1.e-6f)throw std::runtime_error("invalid review camera");
    for(auto& x:v)x/=length;
    return v;
}
Point Cross(Point a,Point b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
std::vector<View> LoadViews(const std::filesystem::path& path){
    // Y-up original camera coordinates, not the remeshed landscape's metres.
    if(!std::filesystem::exists(path))return {
        {{-480,146,-144},{-.17702f,-.10894f,-.97816f},.91556f},
        {{-578.465f,300,-30},{0,-.333f,-.943f},.7f},
        {{-627.09f,215.943f,-643.295f},{.16052f,-.29064f,.94327f},.67f}
    };
    std::vector<View> result;
    std::ifstream in(path);
    View v;
    while(in>>std::ws && !in.eof()){
        if(!(in>>v.eye[0]>>v.eye[1]>>v.eye[2]>>v.forward[0]>>v.forward[1]>>v.forward[2]>>v.width)
           || v.width<.04f || v.width>2 || result.size()>=9)throw std::runtime_error("invalid views.txt");
        result.push_back(v);
    }
    if(result.empty())throw std::runtime_error("empty views.txt");
    return result;
}
void Save(const std::filesystem::path& file,std::vector<std::uint8_t> pixels,int width,int height){
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> image(
        SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(),width,height,32,width*4,SDL_PIXELFORMAT_RGBA32),
        SDL_FreeSurface);
    const auto name=file.u8string();
    if(!image||SDL_SaveBMP(image.get(),reinterpret_cast<const char*>(name.c_str()))!=0)
        throw std::runtime_error(SDL_GetError());
}
}

int RunMaterialReview(SDL_Window* window,vulkan::SdlPlayerPlatform& platform,const LaunchOptions& o){
    auto& host=platform.NativeHost();
    auto& backend=platform.Backend();
    if(o.material_export){
        MaterialWorld world(backend,o.data,o.material_study,{});
        return 0;
    }
    auto& device=backend.device();
    const auto views=LoadViews(o.material_study/"views.txt");
    Study study(o.material_study);
    MaterialWorld world(backend,o.data,{},[&](const auto& bitmap,const auto& name){study.Register(bitmap,name);});
    study.Verify();
    std::ofstream log(o.logs/"materials.txt");
    if(!log)throw std::runtime_error("failed to open material log");
    const bool capture=o.material_capture;
    std::size_t index=0,state=capture?0:3;
    bool reverse=false;
    for(;;){
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            platform.Frames().HandleEvent(e);
            if(e.type==SDL_QUIT || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE))
                return capture?1:0;
            if(e.type!=SDL_KEYDOWN || e.key.repeat || capture)continue;
            const auto key=e.key.keysym.sym;
            if(key==SDLK_ESCAPE)return 0;
            if(key>=SDLK_1 && key<=SDLK_9 && std::size_t(key-SDLK_1)<views.size())index=key-SDLK_1;
            if(key>=SDLK_F1 && key<=SDLK_F4)state=key-SDLK_F1;
            if(key==SDLK_SPACE)state=state==3?0:3;
            if(key==SDLK_l)reverse=!reverse;
        }
        if(!capture && (SDL_GetWindowFlags(window)&SDL_WINDOW_MINIMIZED)){SDL_Delay(80);continue;}
        const auto extent=host.extent();
        if(!extent.width || !extent.height){SDL_Delay(10);continue;}
        portable::RenderCamera camera;
        camera.eye=views[index].eye;
        camera.at=Unit(views[index].forward);
        camera.right=Unit(Cross({0,1,0},camera.at));
        camera.up=Unit(Cross(camera.at,camera.right));
        camera.nearPlane=5.f;camera.farPlane=44700.f;
        camera.viewWindow={views[index].width,views[index].width*extent.height/extent.width};
        const auto sun=Unit({reverse?.74f:-.74f,.75f,.44f});
        study.sunView={Dot(camera.right,sun),Dot(camera.up,sun),Dot(camera.at,sun)};
        study.tangent=camera.viewWindow;
        study.mode=states[state].mode;
        study.matched=0;
        std::string error;
        if(!device.setCamera(camera,error)||!device.beginFrame({157,185,213,255},error))throw std::runtime_error(error);
        try{world.Render();}
        catch(...){
            if(device.endFrame(error))device.discardCompletedFrame(error);
            throw;
        }
        if(capture){
            const auto area=vulkan::ActiveViewport(device);
            const int w=int(area.extent.width),h=int(area.extent.height);
            const auto filename=std::string(states[state].file)+"-"+std::to_string(index+1)+".bmp";
            Save(o.logs/filename,vulkan::CaptureAndPresent(host,device,w,h),w,h);
            log<<filename<<' '<<w<<'x'<<h<<" pbr_batches="<<study.matched<<std::endl;
            if((study.mode==Mode::pbr || study.mode==Mode::flat) && !study.matched)
                throw std::runtime_error("no PBR batches in capture");
            if(++state==std::size(states)){
                state=0;
                if(++index==views.size())break;
            }
        }else{
            if(!device.endFrame(error)||!device.present(error))throw std::runtime_error(error);
            const auto title=portable::i18n::Trf("review.material",
                {std::to_string(index+1), portable::i18n::Tr(states[state].label)});
            if(title!=SDL_GetWindowTitle(window))SDL_SetWindowTitle(window,title.c_str());
        }
    }
    return 0;
}
}
