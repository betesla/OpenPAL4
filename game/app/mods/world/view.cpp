#include "view.h"
#include "world.h"
#include "app/sdl/player_host.h"
#include "render/vulkan/sdl_vulkan_host.h"
#include "render/vulkan/vulkan_frame_capture.h"
#include <SDL.h>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>

namespace pal4::mods {
namespace {
using Json=nlohmann::json;
namespace fs=std::filesystem;
class World {
    using Entry=decltype(&pal4_world_v1);
#ifdef _WIN32
    HMODULE lib_{};
#endif
    Entry invoke_{};
    void* session_{};
    char response_[65536]{};
public:
    World() {
#ifdef _WIN32
        lib_=LoadLibraryExW(L"pal4_combat_host.dll",nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(lib_)invoke_=reinterpret_cast<Entry>(GetProcAddress(lib_,"pal4_world_v1"));
        if(!invoke_){if(lib_)FreeLibrary(lib_);throw std::runtime_error("missing world host");}
#else
        invoke_=&pal4_world_v1;
#endif
    }
    ~World(){
        if(session_)invoke_(&session_,R"({"op":"exit"})",response_,sizeof(response_));
#ifdef _WIN32
        FreeLibrary(lib_);
#endif
    }
    Json operator()(const Json& request){
        if(invoke_(&session_,request.dump().c_str(),response_,sizeof(response_)))throw std::runtime_error(response_);
        return Json::parse(response_).at("data");
    }
};

// Small stock tile presenter for the public grid-world interface. Rules,
// tile positions, HP, interactions and save format belong to the signed world.
struct Canvas {
    std::map<unsigned,std::vector<VkClearRect>> rects;
    void fill(int x,int y,int w,int h,unsigned color) {
        auto right=std::min(800,x+w),bottom=std::min(600,y+h);
        x=std::max(0,x);y=std::max(0,y);
        if(right>x && bottom>y)rects[color].push_back({{{x,y},{unsigned(right-x),unsigned(bottom-y)}},0,1});
    }
    void flush(vulkan::Host& host, VkRect2D area) {
        for(auto& [color,items]:rects) {
            VkClearAttachment a{};a.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT;
            for(int c=0;c<3;++c)a.clearValue.color.float32[c]=((color>>(16-8*c))&255)/255.f;
            a.clearValue.color.float32[3]=1;
            for(auto& item:items) {
                auto& r=item.rect;
                const auto right=(r.offset.x+r.extent.width)*area.extent.width/800;
                const auto bottom=(r.offset.y+r.extent.height)*area.extent.height/600;
                auto x=r.offset.x*area.extent.width/800,y=r.offset.y*area.extent.height/600;
                r={{int(x)+area.offset.x,int(y)+area.offset.y},{right-x,bottom-y}};
            }
            std::erase_if(items,[](const auto& item){return !item.rect.extent.width||!item.rect.extent.height;});
            if(!items.empty())vkCmdClearAttachments(host.commandBuffer(),1,&a,unsigned(items.size()),items.data());
        }
        rects.clear();
    }
};
#ifdef __ANDROID__
// One row of canvas-space buttons; use the same key actions as the desktop
// presenter. No synthetic SDL events or host input pointers enter the guest.
constexpr std::array<SDL_Keycode,8> touchKeys{
    SDLK_LEFT,SDLK_UP,SDLK_DOWN,SDLK_RIGHT,SDLK_SPACE,SDLK_F5,SDLK_F9,SDLK_ESCAPE};
void Controls(Canvas& c) {
    constexpr unsigned icons[][7] = {
        {8,16,32,127,32,16,8}, {8,28,42,73,8,8,8}, {8,8,8,73,42,28,8},
        {8,4,2,127,2,4,8}, {8,28,62,127,62,28,8},
        {126,82,82,65,125,69,127}, {8,8,42,28,8,65,127}, {65,34,20,8,20,34,65}
    };
    for(int i=0;i<8;++i)c.fill(i*100+6,516,88,76,i==4?0x266e66:i==7?0x843f48:0x24435f);
    for(int i=0;i<8;++i)for(int y=0;y<7;++y)for(int x=0;x<7;++x)
        if(icons[i][y] & (64>>x))c.fill(29+i*100+x*6,533+y*6,6,6,0xffe1a3);
}
SDL_Keycode Touch(const SDL_TouchFingerEvent& finger,vulkan::Host& host,portable::RenderDevice& device) {
    const auto size=host.extent();
    const auto view=vulkan::ProjectionViewport(device);
    if(!view.extent.width || !view.extent.height)return SDLK_UNKNOWN;
    const auto x=(finger.x*size.width-view.offset.x)*800/view.extent.width;
    const auto y=(finger.y*size.height-view.offset.y)*600/view.extent.height;
    if(x<0 || x>=800 || y<516 || y>=592)return SDLK_UNKNOWN;
    return touchKeys[static_cast<std::size_t>(x/100)];
}
#endif
void Draw(vulkan::Host& host,portable::RenderDevice& device,const Json& v,const fs::path& file){
    auto rows=v.at("tiles").get<std::vector<std::string>>();
    int w=int(rows.at(0).size()),h=int(rows.size());
    const int size=std::min(738/w,410/h),left=(800-w*size)/2,top=(600-h*size)/2;
    std::string error;
    if(!device.beginFrame({13,25,45,255},error))throw std::runtime_error(error);
    Canvas c;
    auto paint=[&]{c.flush(host,vulkan::ActiveViewport(device));};
    c.fill(left-5,top-5,w*size+10,h*size+10,0x8d7651);
    c.fill(left,top-35,140,10,0x263848);
    c.fill(800-left-140,top-35,140,10,0x263848);
    paint();
    c.fill(left-2,top-2,w*size+4,h*size+4,0x102232);
    c.fill(left,top-35,std::min(140,v.at("hp").get<int>()*10),10,0x84ebd1);
    c.fill(800-left-140,top-35,std::min(140,v.at("enemyHp").get<int>()*10),10,0xfa7f72);
    paint();
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        auto ch=rows[y][x];
        c.fill(left+x*size+1,top+y*size+1,size-2,size-2,
               ch=='#'?0x224351:((x+y)%2?0x172c3d:0x182e40));
    }
    paint();
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        const auto ch=rows[y][x];const int ox=left+x*size,oy=top+y*size;
        const auto pixel=[&](int x0,int y0,int dx,int dy,unsigned rgb){
            c.fill(ox+x0*size/16,oy+y0*size/16,dx*size/16,dy*size/16,rgb);
        };
        if(ch=='#'){
            pixel(1,1,14,1,0x37635e);pixel(1,14,14,1,0x152939);
            pixel(3+(x+y)%5,4,4,1,0x305464);
        }
        if(ch=='*'){pixel(7,2,2,12,0xffef9d);pixel(4,5,8,6,0xffef9d);}
        if(ch=='G'){pixel(3,4,2,10,0xdaa760);pixel(11,4,2,10,0xdaa760);pixel(2,2,12,2,0xffca66);}
        if(ch=='M'){pixel(4,5,8,7,0xf47c68);pixel(4,3,1,2,0xf47c68);pixel(11,3,1,2,0xf47c68);}
        if(x==v.at("x") && y==v.at("y")){
            paint();
            pixel(5,3,6,5,0xffddac);pixel(4,8,8,5,0x60dfcb);pixel(6,1,4,2,0xd4f6dc);
            if(v.at("light").get<int>())pixel(13,5,2,4,0xffc457);
        }
    }
    paint();
    if(v.at("mode")=="won")c.fill(left,600-top+25,738,5,0xffca66);
    paint();
#ifdef __ANDROID__
    Controls(c);
    paint();
    if(file.empty()){
        if(!device.endFrame(error) || !device.present(error))throw std::runtime_error(error);
        return;
    }
#endif
    auto rgba=vulkan::CaptureAndPresent(host,device,800,600);
    if(file.empty())return;
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormatFrom(rgba.data(),800,600,32,3200,SDL_PIXELFORMAT_RGBA32),SDL_FreeSurface);
    if(!surface || SDL_SaveBMP(surface.get(),reinterpret_cast<const char*>(file.u8string().c_str())))
        throw std::runtime_error(SDL_GetError());
}
}

void CheckWorldHealth(const char* root,std::string_view lock) {
    World world;
    const auto state=world({{"op","open"},{"root",root}});
    if(state.at("lock").get_ref<const std::string&>()!=lock ||
       !state.at("view").at("tiles").is_array() || !world({{"op","exit"}}).at("closed").get<bool>())
        throw std::runtime_error("managed world health check failed");
}

int WorldView(int argc,char** argv,const sdl_game::PlayerHost& player,WorldReady ready) {
    int options=3;
#ifdef _WIN32
    if(_wgetenv(L"PAL4_ENGINE_LOCK")){
        // The branch root and both private paths were checked by HealthProbe.
        if(argc<8 || std::string_view(argv[3])!="--save-root" || std::string_view(argv[5])!="--logs" ||
                std::string_view(argv[7])!="--play")throw std::invalid_argument("managed world arguments");
        options=8;
    }
#endif
    const bool automatic=argc==options+2 && std::string_view(argv[options])=="--world-test";
    if(argc!=options && !automatic)throw std::invalid_argument("--world ROOT [--world-test commands.json]");
    const auto root=fs::absolute(fs::u8path(argv[2])).u8string();
    World world;
    auto state=world({{"op","open"},{"root",std::string(root.begin(),root.end())}});
    if(ready)ready(state.at("lock").get_ref<const std::string&>());
    SDL_SetMainReady();
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS))throw std::runtime_error(SDL_GetError());
    struct Cleanup {~Cleanup(){SDL_Quit();}} cleanup;
    auto display=player.SelectTestDisplay();
    if(automatic && !display)throw std::runtime_error("private world replay requires 4K test display");
    int center=SDL_WINDOWPOS_CENTERED_DISPLAY(display?display->index:0);
    std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow(
        "VK",center,center,800,600,SDL_WINDOW_VULKAN|(automatic?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN)),SDL_DestroyWindow);
    if(!window)throw std::runtime_error(SDL_GetError());
    if(display && SDL_GetWindowDisplayIndex(window.get())!=display->index)throw std::runtime_error("unexpected monitor");
    auto host=vulkan::CreateSdlHost(window.get());
    auto device=vulkan::CreateRenderDevice(*host);
    Json actions=Json::array();
    fs::path output;
    if(automatic){
        actions=Json::parse(std::ifstream(fs::u8path(argv[options+1])));
        if(!actions.is_array() || actions.size()>128)throw std::invalid_argument("world replay too long");
        output=fs::absolute(fs::u8path(argv[options+1])).parent_path()/"frames";
        if(!fs::create_directory(output))throw std::invalid_argument("world replay requires new output");
    }
    for(size_t i=0;;++i){
        const auto& v=state.at("view");
        SDL_SetWindowTitle(window.get(),(v.at("title").get<std::string>()+" | "+v.at("message").get<std::string>()+
            " | Arrows: move   Space: act   F5/F9: save/load   Esc: leave").c_str());
        Draw(*host,*device,v,automatic?output/(std::to_string(i)+".bmp"):fs::path{});
        std::cout<<state.dump()<<std::endl;
        Json command;
        if(automatic){
            SDL_PumpEvents();
            if(i>=actions.size())break;
            command=actions.at(i);
        }else{
            SDL_Event e;
            while(command.is_null() && SDL_WaitEvent(&e)){
                vulkan::HandleSdlWindowEvent(*host,window.get(),e);
                if(e.type==SDL_QUIT)return 0;
                SDL_Keycode key=SDLK_UNKNOWN;
                if(e.type==SDL_KEYDOWN && !e.key.repeat)key=e.key.keysym.sym;
#ifdef __ANDROID__
                if(e.type==SDL_FINGERDOWN)key=Touch(e.tfinger,*host,*device);
                if(key==SDLK_AC_BACK)return 0;
                if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_EXPOSED &&
                   vulkan::SdlHostSurfaceReady(*host))Draw(*host,*device,v,{});
#endif
                switch(key){
                case SDLK_ESCAPE:return 0;
                case SDLK_F5:command={{"op","save"}};break;
                case SDLK_F9:command={{"op","load"}};break;
                case SDLK_SPACE:command={{"op",v.at("mode")=="battle"?"attack":"interact"}};break;
                case SDLK_UP:command={{"op","move"},{"direction","north"}};break;
                case SDLK_DOWN:command={{"op","move"},{"direction","south"}};break;
                case SDLK_LEFT:command={{"op","move"},{"direction","west"}};break;
                case SDLK_RIGHT:command={{"op","move"},{"direction","east"}};break;
                }
            }
        }
        try{state=world(command);}
        catch(const std::exception& e){if(automatic)throw;std::cerr<<e.what()<<std::endl;}
    }
    return world({{"op","exit"}}).at("closed").get<bool>()?0:1;
}
}
