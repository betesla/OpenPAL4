#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "vulkan_player_display_settings.h"
#include "vulkan_title_settings_platform.h"
#include <SDL.h>
#if defined(_WIN32)
#include <windows.h>
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {
using namespace portable;
void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(std::string(what)+": "+SDL_GetError());}
struct MonitorEntry {std::string id,label;SDL_Rect bounds{};int index{};};
#if defined(_WIN32)
struct FindMonitor {SDL_Rect bounds;std::string id;};
BOOL CALLBACK FindDevice(HMONITOR monitor,HDC,LPRECT,LPARAM data){
    auto& find=*reinterpret_cast<FindMonitor*>(data);MONITORINFOEXA info{};info.cbSize=sizeof(info);
    if(GetMonitorInfoA(monitor,reinterpret_cast<MONITORINFO*>(&info)) && info.rcMonitor.left==find.bounds.x && info.rcMonitor.top==find.bounds.y &&
       info.rcMonitor.right-info.rcMonitor.left==find.bounds.w && info.rcMonitor.bottom-info.rcMonitor.top==find.bounds.h){find.id=info.szDevice;return FALSE;}
    return TRUE;
}
#endif
std::vector<MonitorEntry> Displays(){
    const int count=SDL_GetNumVideoDisplays();Check(count>0,"enumerate displays");std::vector<MonitorEntry> out;out.reserve(count);
    for(int i=0;i<count;++i){SDL_Rect bounds{};Check(SDL_GetDisplayBounds(i,&bounds)==0,"read display bounds");std::string id;
#if defined(_WIN32)
        FindMonitor find{bounds,{}};
        EnumDisplayMonitors(nullptr,nullptr,FindDevice,reinterpret_cast<LPARAM>(&find));
        id=std::move(find.id);
#endif
        const char* label=SDL_GetDisplayName(i);if(id.empty())id="sdl:"+std::to_string(i);
        out.push_back({std::move(id),label?label:"Display "+std::to_string(i+1),bounds,i});}
    return out;
}
int DisplayIndex(const std::vector<MonitorEntry>& displays,std::string_view id,int current){
    if(id.empty())return current;
    const auto it=std::find_if(displays.begin(),displays.end(),[&](const auto& d){return d.id==id;});
    if(it==displays.end())throw std::invalid_argument("selected monitor is no longer available");return it->index;
}
#ifdef _WIN32
// SDL window sizes are client pixels in the DPI-aware player. The taskbar
// and non-client decoration must also fit on the *target* monitor.
void FitWindow(SDL_Window* window,int display,PlayerDisplaySettings& target){
    SDL_Rect area{};
    Check(SDL_GetDisplayUsableBounds(display,&area)==0,"read monitor work area");
    int top{},left{},bottom{},right{};
    if(SDL_GetWindowBordersSize(window,&top,&left,&bottom,&right)!=0 || top<=0){
        top=GetSystemMetrics(SM_CYCAPTION)+GetSystemMetrics(SM_CYFRAME);
        bottom=GetSystemMetrics(SM_CYFRAME);
        left=right=GetSystemMetrics(SM_CXFRAME);
    }
    const int maxW=area.w-left-right-16,maxH=area.h-top-bottom-16;
    if(maxW<=0 || maxH<=0)throw std::runtime_error("invalid monitor work area");
    const double scale=std::min({1.,double(maxW)/target.width,double(maxH)/target.height});
    target.width=std::clamp(int(std::floor(target.width*scale)),std::min(640,maxW),maxW);
    target.height=std::clamp(int(std::floor(target.height*scale)),std::min(480,maxH),maxH);
    SDL_SetWindowSize(window,target.width,target.height);
    SDL_SetWindowPosition(window,area.x+left+(area.w-left-right-target.width)/2,
                                 area.y+top+(area.h-top-bottom-target.height)/2);
}
#endif
void Persist(const std::filesystem::path& path,const PlayerDisplaySettings& value){
    std::filesystem::create_directories(path.parent_path());auto temp=path;temp+=".tmp";
    try{std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out)throw std::runtime_error("cannot create display settings");
        out<<"PAL4_VULKAN_DISPLAY 1\n"<<value.width<<' '<<value.height<<' '<<static_cast<int>(value.mode)<<' '<<int(value.vsync)<<'\n'<<std::quoted(value.monitor)<<'\n';
        out.flush();if(!out)throw std::runtime_error("cannot write display settings");out.close();if(!out)throw std::runtime_error("cannot close display settings");
#if defined(_WIN32)
        if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("cannot replace display settings");
#else
        std::filesystem::rename(temp,path);
#endif
    }catch(...){std::error_code ignored;std::filesystem::remove(temp,ignored);throw;}
}

class SdlTitleSettings final : public VulkanTitleSettingsPlatform {
public:
    SdlTitleSettings(SDL_Window* window, const std::filesystem::path& root,
                         VulkanTitleDisplayStartup startup, VulkanTitleDisplayHooks hooks)
        : startup_(startup), hooks_(std::move(hooks)), vsync_(!startup.uncapped),
          display_(window, root, {
              [this]{return vsync_;},
              [this](bool vsync){
                  hooks_.setUncapped(!vsync);
                  vsync_=vsync;
                  return true;
              }}) {}
    bool SystemOwnsDisplay() const noexcept override { return false; }
    bool Vsync() const noexcept override { return vsync_; }
    std::string ControllerDescription() const override { return {}; }
    PlayerDisplaySettings Current() const override { return display_.Current(); }
    std::vector<PlayerMonitor> Monitors() const override { return display_.Monitors(); }
    std::vector<PlayerDisplayMode> Modes(std::string_view monitor) const override {return display_.Modes(monitor);}
    std::string Restore() override {
        if(startup_.hidden || startup_.testDisplay)return {};
        const auto saved=display_.Saved();
        auto requested=saved.value_or(display_.Current());
#ifdef _WIN32
        if(!saved && requested.mode!=PlayerWindowMode::windowed)return {};
        const auto monitors=display_.Monitors();
        if(std::none_of(monitors.begin(),monitors.end(),[&](const auto& m){return m.id==requested.monitor;})){
            requested.monitor=display_.Current().monitor;
            requested.mode=PlayerWindowMode::windowed;
        }
#else
        if(!saved)return {};
#endif
        if(startup_.width)requested.width=*startup_.width;
        if(startup_.height)requested.height=*startup_.height;
        if(startup_.fullscreen)requested.mode=PlayerWindowMode::borderless;
        if(startup_.uncapped)requested.vsync=false;
        const auto result=display_.Apply(requested,false);
        hooks_.resize();
        return result.success?std::string{}:result.message;
    }
    std::optional<PlayerDisplaySettings> Apply(const PlayerDisplaySettings& requested) override {
        const auto current=display_.Current();
        if(requested==current)return {};
        if (startup_.testDisplay &&
            (requested.mode==PlayerWindowMode::fullscreen ||
             (!requested.monitor.empty() && requested.monitor!=current.monitor)))
            throw std::runtime_error("the test display is pinned and only windowed or borderless modes are available");
        const auto result=display_.Apply(requested);
        hooks_.resize();
        if(!result.success)throw std::runtime_error(result.message);
        return result.actual;
    }
private:
    VulkanTitleDisplayStartup startup_;
    VulkanTitleDisplayHooks hooks_;
    bool vsync_;
    VulkanPlayerDisplaySettings display_;
};

}

std::unique_ptr<VulkanTitleSettingsPlatform> CreateVulkanTitleSettingsPlatform(
    SDL_Window* window, const std::filesystem::path& root, VulkanTitleDisplayStartup startup,
    VulkanTitleDisplayHooks hooks) {
    return std::make_unique<SdlTitleSettings>(window,root,startup,std::move(hooks));
}

VulkanPlayerDisplaySettings::VulkanPlayerDisplaySettings(SDL_Window* window,std::filesystem::path root,VulkanDisplayVsyncHooks hooks)
    :window_(window),config_(std::move(root)/"player-display-settings.ini"),vsync_(std::move(hooks)){
    if(!window_ || config_.parent_path().empty() || !vsync_.read)throw std::invalid_argument("display settings require a window, private save root and vsync reader");
}
PlayerDisplaySettings VulkanPlayerDisplaySettings::Current() const{
    PlayerDisplaySettings result;SDL_GetWindowSize(window_,&result.width,&result.height);const auto flags=SDL_GetWindowFlags(window_);
    result.mode=(flags&SDL_WINDOW_FULLSCREEN_DESKTOP)==SDL_WINDOW_FULLSCREEN_DESKTOP?PlayerWindowMode::borderless:
        (flags&SDL_WINDOW_FULLSCREEN)?PlayerWindowMode::fullscreen:PlayerWindowMode::windowed;
    result.vsync=vsync_.read();const auto displays=Displays();const int current=SDL_GetWindowDisplayIndex(window_);Check(current>=0 && current<int(displays.size()),"read window display");result.monitor=displays[current].id;return result;
}
std::vector<PlayerMonitor> VulkanPlayerDisplaySettings::Monitors()const{std::vector<PlayerMonitor> out;for(const auto& d:Displays())out.push_back({d.id,d.label});return out;}
std::vector<PlayerDisplayMode> VulkanPlayerDisplaySettings::Modes(std::string_view monitor)const{
    const auto displays=Displays();const int display=DisplayIndex(displays,monitor,SDL_GetWindowDisplayIndex(window_));
    Check(display>=0 && display<int(displays.size()),"select display");const int count=SDL_GetNumDisplayModes(display);Check(count>=0,"enumerate display modes");
    std::vector<PlayerDisplayMode> out;for(int i=0;i<count;++i){SDL_DisplayMode m{};Check(SDL_GetDisplayMode(display,i,&m)==0,"read display mode");
        if(m.w<640 || m.h<480)continue;PlayerDisplayMode v{m.w,m.h};if(std::find(out.begin(),out.end(),v)==out.end())out.push_back(v);}
    const auto current=Current();PlayerDisplayMode v{current.width,current.height};if(std::find(out.begin(),out.end(),v)==out.end())out.push_back(v);
    std::sort(out.begin(),out.end(),[](auto a,auto b){return a.width!=b.width?a.width<b.width:a.height<b.height;});return out;
}
std::optional<PlayerDisplaySettings> VulkanPlayerDisplaySettings::Saved()const{
    std::ifstream in(config_,std::ios::binary);if(!in){if(!std::filesystem::exists(config_))return {};throw std::runtime_error("cannot read display settings");}
    std::string magic;int version{},mode{},sync{};PlayerDisplaySettings result;
    if(!(in>>magic>>version>>result.width>>result.height>>mode>>sync>>std::quoted(result.monitor)) || magic!="PAL4_VULKAN_DISPLAY" || version!=1 ||
       result.width<640 || result.height<480 || mode<0 || mode>2 || sync<0 || sync>1)throw std::runtime_error("invalid saved display settings");
    result.mode=static_cast<PlayerWindowMode>(mode);result.vsync=sync!=0;return result;
}
VulkanDisplayApplyResult VulkanPlayerDisplaySettings::Apply(const PlayerDisplaySettings& requested,bool persist){
    const auto before=Current();VulkanDisplayApplyResult result{false,false,{},before};int oldX{},oldY{};SDL_GetWindowPosition(window_,&oldX,&oldY);
    SDL_DisplayMode oldMode{};const bool haveMode=SDL_GetWindowDisplayMode(window_,&oldMode)==0;bool vsyncChanged=false,windowChanged=false;
    try{
        if(requested.width<640 || requested.height<480 || requested.width>16384 || requested.height>16384)throw std::invalid_argument("invalid display size");
        if(requested.mode!=PlayerWindowMode::windowed && requested.mode!=PlayerWindowMode::fullscreen && requested.mode!=PlayerWindowMode::borderless)throw std::invalid_argument("invalid display mode");
        const auto displays=Displays();const int display=DisplayIndex(displays,requested.monitor,SDL_GetWindowDisplayIndex(window_));
        if(display<0 || display>=int(displays.size()))throw std::runtime_error("current display is unavailable");
        if(requested.vsync!=before.vsync && !vsync_.apply)throw std::runtime_error("Vulkan vsync setting is unavailable");
        SDL_DisplayMode mode{};if(requested.mode==PlayerWindowMode::fullscreen){SDL_DisplayMode desired{};desired.w=requested.width;desired.h=requested.height;
            if(!SDL_GetClosestDisplayMode(display,&desired,&mode) || mode.w!=desired.w || mode.h!=desired.h)throw std::invalid_argument("fullscreen resolution is unavailable");}
        windowChanged=true;Check(SDL_SetWindowFullscreen(window_,0)==0,"leave fullscreen");
        SDL_SetWindowPosition(window_,SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display));
        if(requested.mode==PlayerWindowMode::fullscreen){Check(SDL_SetWindowDisplayMode(window_,&mode)==0,"set display mode");Check(SDL_SetWindowFullscreen(window_,SDL_WINDOW_FULLSCREEN)==0,"enter fullscreen");}
        else if(requested.mode==PlayerWindowMode::borderless)Check(SDL_SetWindowFullscreen(window_,SDL_WINDOW_FULLSCREEN_DESKTOP)==0,"enter borderless fullscreen");
        auto expected=requested;
        if(requested.mode==PlayerWindowMode::windowed){
#ifdef _WIN32
            FitWindow(window_,display,expected);
#else
            SDL_SetWindowSize(window_,requested.width,requested.height);
#endif
        }
        if(requested.vsync!=before.vsync){vsyncChanged=true;if(!vsync_.apply(requested.vsync))throw std::runtime_error("Vulkan vsync change failed");}
        result.actual=Current();if(result.actual.monitor!=displays[display].id || result.actual.mode!=requested.mode || result.actual.vsync!=requested.vsync ||
            (requested.mode!=PlayerWindowMode::borderless && (result.actual.width!=expected.width || result.actual.height!=expected.height)))throw std::runtime_error("display settings did not take effect");
        if(persist)Persist(config_,result.actual);result.success=true;return result;
    }catch(const std::exception& e){result.message=e.what();
        if(!windowChanged && !vsyncChanged)return result;
        if(SDL_SetWindowFullscreen(window_,0)!=0)result.recovery_failed=true;
        SDL_SetWindowPosition(window_,oldX,oldY);SDL_SetWindowSize(window_,before.width,before.height);
        if(haveMode && SDL_SetWindowDisplayMode(window_,&oldMode)!=0)result.recovery_failed=true;
        const Uint32 flags=before.mode==PlayerWindowMode::fullscreen?SDL_WINDOW_FULLSCREEN:before.mode==PlayerWindowMode::borderless?SDL_WINDOW_FULLSCREEN_DESKTOP:0;
        if(flags && SDL_SetWindowFullscreen(window_,flags)!=0)result.recovery_failed=true;
        if(vsyncChanged){try{if(!vsync_.apply || !vsync_.apply(before.vsync))result.recovery_failed=true;}catch(...){result.recovery_failed=true;}}
        try{result.actual=Current();}catch(...){result.recovery_failed=true;}return result;
    }
}
}
