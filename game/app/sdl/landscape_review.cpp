#include "ui/game/ui_i18n.h"
#include "landscape_review.h"
#include "landscape/renderer.h"
#include "sdl_player_platform.h"
#include "vulkan_frame_capture.h"
#include "vulkan_render_device.h"
#include "core/effects/render_backend.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::sdl_game {
namespace {
using Vec=std::array<float,3>;
using Clock=std::chrono::steady_clock;
Vec Add(Vec a,Vec b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
Vec Scale(Vec a,float f){return {a[0]*f,a[1]*f,a[2]*f};}
Vec Cross(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
Vec Normalize(Vec a){const float n=std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);if(n<1e-6f||!std::isfinite(n))throw std::runtime_error("invalid landscape camera direction");return Scale(a,1/n);}
struct Camera {
    Vec eye{};float yaw{},pitch{},tanX{};
    void Load(const vulkan::landscape::View& v){
        eye=v.eye;const auto f=Normalize(v.forward);yaw=std::atan2(f[1],f[0]);pitch=std::clamp(std::asin(std::clamp(f[2],-1.f,1.f)),-1.5707f,1.5707f);tanX=v.tanHalfFovX;
        if(!std::isfinite(tanX)||tanX<=0)throw std::runtime_error("invalid landscape camera fov");
    }
    Vec Forward()const{return {std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),std::sin(pitch)};}
    portable::RenderCamera Make(float aspect)const{
        portable::RenderCamera c;c.eye=eye;c.at=Forward();
        // RenderDevice's projection flips X: camera.right is screen-left.
        c.right=Normalize(Cross(Vec{0,0,1},c.at));c.up=Normalize(Cross(c.at,c.right));
        c.nearPlane=.05f;c.farPlane=280.f;c.viewWindow={tanX,tanX/aspect};return c;
    }
};
struct ReviewLight {
    const char* label;
    std::array<float,2> sunXY;
};
constexpr ReviewLight daylight[]{
    {"review.valley",vulkan::landscape::Lighting{}.sunXY},
    {"review.high",{-.36f,-.17f}},
    {"review.back",{.345f,.558f}},
    {"review.old",{-.6410035f,.3780021f}}
};
struct Still {
    const char* filename;
    int light;
    bool grade;
    bool bounce;
};
constexpr Still stills[]{
    {"landscape-",0,true,true}, {"landscape-base-",0,false,true},
    {"landscape-high-",1,true,true}, {"landscape-cross-",2,true,true},
    {"landscape-baked-",0,true,false}, {"landscape-matched-",3,true,true}
};

struct Stats {std::vector<double> frame,gpuScene,gpuBlit;};
double Mean(const std::vector<double>& a){return a.empty()?0.:std::accumulate(a.begin(),a.end(),0.)/a.size();}
double Percentile(std::vector<double> a, double fraction){
    if(a.empty())return 0.;
    const auto rank=static_cast<std::size_t>(std::ceil(fraction*a.size())-1);
    std::nth_element(a.begin(),a.begin()+rank,a.end());
    return a[rank];
}
void WriteStats(std::ostream& out, int view, const Stats& stats, bool captured){
    const auto& ms=stats.frame;
    const double avg=Mean(ms);
    const auto overBudget=std::count_if(ms.begin(),ms.end(),[](double t){return t>1000./60.;});
    out<<"view "<<view<<" frames="<<ms.size()<<" screenshot="<<captured
       <<" fps="<<(avg>0?1000/avg:0)<<" mean_ms="<<avg
       <<" p95_ms="<<Percentile(ms,.95)<<" p99_ms="<<Percentile(ms,.99)
       <<" over_60hz_budget="<<overBudget
       <<" gpu_scene_mean_ms="<<Mean(stats.gpuScene)
       <<" gpu_scene_p95_ms="<<Percentile(stats.gpuScene,.95)
       <<" gpu_scene_samples="<<stats.gpuScene.size()
       <<" gpu_blit_mean_ms="<<Mean(stats.gpuBlit)
       <<" gpu_blit_samples="<<stats.gpuBlit.size()<<'\n';
}
void SaveBmp(const std::filesystem::path& path,std::vector<std::uint8_t>& pixels,int w,int h){
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    SDL_Surface* surface=SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(),w,h,32,w*4,SDL_PIXELFORMAT_RGBA32);
    if(!surface)throw std::runtime_error(SDL_GetError());
    const auto u8=path.u8string();const std::string name(u8.begin(),u8.end());
    const int result=SDL_SaveBMP(surface,name.c_str());SDL_FreeSurface(surface);
    if(result)throw std::runtime_error(SDL_GetError());
}
}
int RunLandscapeReview(SDL_Window* window,vulkan::SdlPlayerPlatform& platform,const std::filesystem::path& package,
                       const std::filesystem::path& logs,int frameLimit){
    if(!window||frameLimit<0||(frameLimit>0&&frameLimit<3))throw std::invalid_argument("landscape review needs a window and at least three test frames");
    std::filesystem::create_directories(logs);
    auto& host=platform.NativeHost();auto& device=platform.Backend().device();auto& frames=platform.Frames();
    auto world=vulkan::landscape::CreateWorld(host,device,package);
    auto views=vulkan::landscape::Views(*world);
    if(views.size()<3)throw std::runtime_error("landscape package needs three camera views");
    VkPhysicalDeviceProperties properties{};vkGetPhysicalDeviceProperties(host.physicalDevice(),&properties);
    Camera camera;camera.Load(views[0]);std::array<Stats,3> stats;
    bool quit=false,dragging=false,clearGrade=true;int selected=0;auto previous=Clock::now(),lastCompleted=previous;
    auto titleTime=previous;int titleFrames=0;constexpr int warmup=45;
    const int testCounts[3]={frameLimit/3+(frameLimit%3>0),frameLimit/3+(frameLimit%3>1),frameLimit/3};
    int lightIndex=0;
    bool liveBounce=true, stillTime=false;
    std::size_t captureIndex=0;
    int segmentFrame=0;bool screenshotPending=frameLimit>0;std::array<bool,3> captured{};
    while(!quit){
        SDL_Event e;while(SDL_PollEvent(&e)){
            frames.HandleEvent(e);
            if(e.type==SDL_QUIT)quit=true;
            if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_CLOSE&&e.window.windowID==SDL_GetWindowID(window))quit=true;
            if(e.type==SDL_KEYDOWN&&!e.key.repeat){
                if(e.key.keysym.sym==SDLK_ESCAPE)quit=true;
                if(frameLimit==0&&e.key.keysym.sym==SDLK_g)clearGrade=!clearGrade;
                if(frameLimit==0&&e.key.keysym.sym==SDLK_l)lightIndex=(lightIndex+1)%int(std::size(daylight));
                if(frameLimit==0&&e.key.keysym.sym==SDLK_b)liveBounce=!liveBounce;
                if(frameLimit==0&&e.key.keysym.sym==SDLK_SPACE)stillTime=!stillTime;
                if(frameLimit==0&&e.key.keysym.sym>=SDLK_1&&e.key.keysym.sym<=SDLK_3){selected=int(e.key.keysym.sym-SDLK_1);camera.Load(views[selected]);}
            }
            if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_RIGHT)dragging=true;
            if(e.type==SDL_MOUSEBUTTONUP&&e.button.button==SDL_BUTTON_RIGHT)dragging=false;
            if(frameLimit==0&&dragging&&e.type==SDL_MOUSEMOTION){camera.yaw-=e.motion.xrel*.003f;camera.pitch=std::clamp(camera.pitch-e.motion.yrel*.003f,-1.54f,1.54f);}
        }
        if(quit)break;
        if(!frames.ReadyToPresent()){SDL_Delay(10);previous=lastCompleted=Clock::now();continue;}
        const auto start=Clock::now();const float dt=std::min(.1f,std::chrono::duration<float>(start-previous).count());previous=start;
        if(frameLimit==0){
            const auto* keys=SDL_GetKeyboardState(nullptr);const auto forward=camera.Forward();const auto left=Normalize(Cross(Vec{0,0,1},forward));
            const float speed=5.f*dt;
            if(keys[SDL_SCANCODE_W])camera.eye=Add(camera.eye,Scale(forward,speed));
            if(keys[SDL_SCANCODE_S])camera.eye=Add(camera.eye,Scale(forward,-speed));
            if(keys[SDL_SCANCODE_A])camera.eye=Add(camera.eye,Scale(left,speed));
            if(keys[SDL_SCANCODE_D])camera.eye=Add(camera.eye,Scale(left,-speed));
            if(keys[SDL_SCANCODE_Q])camera.eye[2]-=speed;if(keys[SDL_SCANCODE_E])camera.eye[2]+=speed;
        }else if(!screenshotPending){
            // Bounded repeatable sub-metre drift, independent of runtime speed.
            camera.Load(views[selected]);camera.eye=Add(camera.eye,Scale(Normalize(Cross(Vec{0,0,1},camera.Forward())),.12f*std::sin(segmentFrame*.025f)));
        }
        std::string error;const auto extent=host.extent();
        if(!extent.width||!extent.height){SDL_Delay(10);continue;}
        if(!device.setCamera(camera.Make(float(extent.width)/float(extent.height)),error))throw std::runtime_error(error);
        const Still state=screenshotPending?stills[captureIndex]:Still{"",lightIndex,clearGrade,liveBounce};
        const auto& sun=daylight[state.light];
        vulkan::landscape::Prepare(*world,{state.grade,screenshotPending||stillTime?1.25f:-1.f,
                                          {sun.sunXY,state.bounce}});
        if(!device.beginFrame({190,208,217,255},error))throw std::runtime_error(error);
        try {world->Render({}, {}, {}, {});}
        catch(...){
            if(device.endFrame(error))device.discardCompletedFrame(error);
            throw;
        }
        if(screenshotPending){
            const auto area=vulkan::ActiveViewport(device);const int w=int(area.extent.width),h=int(area.extent.height);
            auto pixels=vulkan::CaptureAndPresent(host,device,w,h);
            SaveBmp(logs/(state.filename+std::to_string(selected+1)+".bmp"),pixels,w,h);
            if(++captureIndex<std::size(stills))continue;
            captureIndex=0;
            captured[selected]=true;screenshotPending=false;segmentFrame=0;previous=lastCompleted=Clock::now();continue;
        }
        if(!device.endFrame(error)||!device.present(error))throw std::runtime_error(error);
        const auto end=Clock::now();const double ms=std::chrono::duration<double,std::milli>(end-lastCompleted).count();lastCompleted=end;
        if(frameLimit>0){
            if(segmentFrame>=warmup){auto& s=stats[selected];s.frame.push_back(ms);const auto timing=host.LastGpuTiming();
                if(timing.sceneValid)s.gpuScene.push_back(timing.sceneMs);if(timing.blitValid)s.gpuBlit.push_back(timing.blitMs);}
            if(++segmentFrame>=warmup+testCounts[selected]){
                if(++selected==3)break;
                camera.Load(views[selected]);screenshotPending=true;segmentFrame=0;
            }
        }else if(!(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN)){
            ++titleFrames;const double elapsed=std::chrono::duration<double>(end-titleTime).count();
            if(elapsed>=.5){
                namespace lang = portable::i18n;
                const std::string title=lang::Trf("review.land",{std::to_string(selected+1)})
                    +"  ·  "+lang::Tr(sun.label)+" [L]  ·  "+lang::Tr(liveBounce?"review.bounce":"review.off")
                    +(stillTime?"  ·  "+lang::Tr("review.freeze"):"")
                    +"  ·  "+lang::Tr(clearGrade?"review.bright":"review.neutral")
                    +"  ·  "+std::to_string(extent.width)+" x "+std::to_string(extent.height)
                    +"  ·  "+std::to_string(int(titleFrames/elapsed+.5))+" FPS";
                SDL_SetWindowTitle(window,title.c_str());titleFrames=0;titleTime=end;
            }
        }
    }
    if(frameLimit>0){
        std::ofstream out(logs/"landscape.txt");if(!out)throw std::runtime_error("cannot write landscape metrics");
        const auto extent=host.extent();out<<"GPU: "<<properties.deviceName<<"\nextent: "<<extent.width<<'x'<<extent.height<<"\nframe time includes present; screenshot and warmup excluded\n";
        for(int i=0;i<3;++i)WriteStats(out,i+1,stats[i],captured[i]);
        if(!out)throw std::runtime_error("failed writing landscape metrics");
        if(quit)return 1;
    }
    return 0;
}
}
