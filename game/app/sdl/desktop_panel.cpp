#include "desktop_panel.h"
#ifdef PAL4_DESKTOP_MACOS
#include "../../ports/apple/apple_player.h"
#else
#include "desktop_panel_settings.h"
#include <fstream>
#endif
#include <stdexcept>
#include <string>
#include "story_speed_hint.h"
#include "core/session/party_debug_actions.h"
#include <cstdio>
namespace pal4::vulkan { std::uint32_t PresentedFrameCount() noexcept; }
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace pal4::sdl_game {
namespace {
// SDL events, simulation and overlay draws all run on the game thread.
#ifdef PAL4_DESKTOP_MACOS
auto& settings=appleSettings;
#else
DesktopPanelSettings settings;
std::filesystem::path preferences;
void SavePanelSettings() {
    // These controls are optional: a read-only save root must not block play.
    std::ofstream out(preferences);
    if(out)settings.Write(out);
}
#endif
enum Action { None, Tab, Feedback, Title, Advance, AutoSpeed, HP, Rage, MP, Lock, Money, Chase, Lethal, Fps, Graph,
              Confirm, Cancel, Hold, Block, Collapse, Debug };
struct Control {
    Action action;
    float x,y,w,h;
    bool Contains(float px,float py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};
struct {
    bool feedback{}, title{}, lock{}, chase{}, lethal{}, story{};
    std::uint64_t movie{}, heldMovie{}, since{};
    Action pressed{};
    void ResetHold() { since=0; heldMovie=0; }
    bool Held() const { return since && SDL_GetTicks64()-since>=800; }
} panel;
portable::PartyDebugQueue debugQueue;
}
bool TakeDesktopFeedbackRequest() noexcept { return std::exchange(panel.feedback,false); }
bool StoryAutoAdvanceEnabled() noexcept { return settings.advance; }
bool StoryAutoSpeedEnabled() noexcept { return settings.speed; }
bool TakeReturnToTitleRequest() noexcept { return std::exchange(panel.title,false); }
portable::PartyDebugActions TakePartyDebugActions() noexcept {
    return debugQueue.Take();
}
void DesktopPanel::PresentMovieSkip(std::uint64_t id) {
    if(panel.movie!=id)panel.ResetHold();
    panel.movie=id;
}
bool DesktopPanel::ConsumeMovieSkip(std::uint64_t id) {
    if(!id || panel.heldMovie!=id || !panel.Held())return false;
    panel.ResetHold();
    return true;
}
void DesktopPanel::PresentStorySpeed(bool available) {
    if(!available && !panel.movie)panel.ResetHold();
    panel.story=available;
}
bool DesktopPanel::StorySpeedHeld() const {
    return panel.story && !panel.movie && panel.Held();
}

struct DesktopPanel::Impl {
    Rml::Context* context{};
    Rml::ElementDocument* document{};
    std::vector<Control> controls;
    int width{},height{};
    float startX{}, startY{},unit{};
    bool open{},confirm{},drag{},finger{},playing{};
    SDL_FingerID owner{};
    std::string previous;
    std::vector<float> history;
    std::uint32_t frames{};
    std::uint64_t sampleTime{};
    StorySpeedHint storyHint;
    bool paused{};
    void Sample() {
        if(paused || (!settings.fps && !settings.graph)){
            history.clear();sampleTime=0;return;
        }
        auto now=SDL_GetTicks64();
        if(sampleTime && now-sampleTime<500)return;
        auto count=vulkan::PresentedFrameCount();
        if(sampleTime){
            if(history.size()==60)history.erase(history.begin());
            history.push_back(float(count-frames)*1000.f/float(now-sampleTime));
        }
        sampleTime=now;frames=count;
    }
    Impl() {
        context=Rml::CreateContext("pal4-desktop-panel",{800,600});
        if(!context)throw std::runtime_error("无法创建悬浮菜单");
        document=context->LoadDocumentFromMemory(R"(<rml><head><style>
          body { font-family:pal4-system; color:#f8f6e8; }
          div { position:absolute; box-sizing:border-box; text-align:center;
                border-radius:7px; background-color:#173738ed; border:1px #85ac9d; }
          .active { background-color:#326b5f; border-color:#e4c990; color:#ffe3a2; }
          .toggle { text-align:left; padding-left:2.2em; white-space:nowrap; }
          .box { display:block; position:absolute; box-sizing:border-box; left:0.61em; top:0.55em;
                 width:1.08em; height:1.08em; border-radius:0.27em; border:1.5px #a2c7ba;
                 background-color:#102d30; }
          .checked { background-color:#ffdfa0; border-width:0px; }
          .short, .long { display:block; position:absolute; height:0.16em;
                          background-color:#184942; border-radius:0.08em; transform-origin:0% 50%; }
          .short { left:0.20em; top:0.43em; width:0.39em; transform:rotate(45deg); }
          .long { left:0.37em; top:0.72em; width:0.74em; transform:rotate(-48deg); }
          .notice { background-color:#172c33fa; color:#f4d395; }
        </style></head><body></body></rml>)");
        if(!document){
            Rml::RemoveContext("pal4-desktop-panel");
            throw std::runtime_error("无法加载悬浮菜单");
        }
        document->Show();
    }
    ~Impl() { Rml::RemoveContext("pal4-desktop-panel"); panel={}; }
    void Release() {
        if(panel.pressed==Hold && !panel.movie)storyHint.Reveal(SDL_GetTicks64()/1000.);
        panel.pressed=None;
        panel.ResetHold();
        drag=false;
    }
    void Activate(Action action) {
        // A second click may have been queued before the panel was redrawn.
        if(action>=HP && action<=Lethal && (!settings.debug || !playing))return;
        switch(action){
        case Tab: open=!open;confirm=false;break;
        case Collapse: open=false;break;
        case Feedback: panel.feedback=true;open=false;break;
        case Title: if(playing)confirm=true;break;
        case Cancel: confirm=false;break;
        case Confirm: panel.title=true;open=confirm=false;break;
        case Advance: settings.advance=!settings.advance;SavePanelSettings();break;
        case AutoSpeed: settings.speed=!settings.speed;SavePanelSettings();break;
        case Debug:
            settings.debug=!settings.debug;
            if(!settings.debug){
                panel.lock=panel.chase=panel.lethal=false;
                debugQueue.Reset();
            }
            break;
        case HP: debugQueue.Submit(1);break;
        case Rage: debugQueue.Submit(2);break;
        case MP: debugQueue.Submit(3);break;
        case Lock: panel.lock=!panel.lock;debugQueue.Submit(panel.lock?4:5);break;
        case Money: debugQueue.Submit(7);break;
        case Chase: panel.chase=!panel.chase;debugQueue.Submit(panel.chase?8:9);break;
        case Lethal: panel.lethal=!panel.lethal;debugQueue.Submit(panel.lethal?10:11);break;
        case Fps: settings.fps=!settings.fps;SavePanelSettings();break;
        case Graph: settings.graph=!settings.graph;SavePanelSettings();break;
        default: break;
        }
    }
    Action Hit(float x,float y) const {
        for(auto& c:controls)if(c.Contains(x,y))return c.action;
        return confirm?Block:None;
    }
    bool Event(const SDL_Event& e, SDL_Window* window) {
        if(e.type==SDL_APP_WILLENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
            Release();paused=true;sampleTime=0;history.clear();return false;
        }
        if(e.type==SDL_APP_DIDENTERFOREGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED))paused=false;
        bool touch=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERUP || e.type==SDL_FINGERMOTION;
        bool motion=e.type==SDL_MOUSEMOTION;
        if(!touch && !motion && e.type!=SDL_MOUSEBUTTONDOWN && e.type!=SDL_MOUSEBUTTONUP){
            if(e.type==SDL_KEYDOWN && DesktopPanelShortcut(e.key.keysym.sym,e.key.keysym.mod,open,panel.movie!=0)){
                if(!e.key.repeat){ Release();Activate(confirm?Cancel:Tab); }
                return true;
            }
            return false;
        }
        if(!touch && (motion ? e.motion.which==SDL_TOUCH_MOUSEID :
            e.button.which==SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT))return false;
        int w,h;SDL_GetWindowSize(window,&w,&h);
        if(!width || !height || w<=0 || h<=0)return false;
        float x=touch?e.tfinger.x*width:float(motion?e.motion.x:e.button.x)*width/w;
        float y=touch?e.tfinger.y*height:float(motion?e.motion.y:e.button.y)*height/h;
        auto hit=Hit(x,y);
        if(panel.pressed!=None){
            if(touch!=finger || (touch && e.tfinger.fingerId!=owner))return false;
            if(panel.pressed==Tab && (drag || std::hypot(x-startX,y-startY)>6*unit)){
                drag=true;
                settings.position=std::clamp(x/width,0.f,1.f);
                settings.height=std::clamp(y/height,.05f,.95f);
            }
            if(panel.pressed==Hold && hit!=Hold)panel.ResetHold();
            if(e.type==SDL_FINGERUP || e.type==SDL_MOUSEBUTTONUP){
                if(drag)SavePanelSettings();
                else if(panel.pressed==hit)Activate(hit);
                Release();
            }
            return true;
        }
        if((e.type==SDL_FINGERDOWN || e.type==SDL_MOUSEBUTTONDOWN) && hit!=None){
            panel.pressed=hit;
            finger=touch;
            if(touch)owner=e.tfinger.fingerId;
            startX=x;startY=y;
            if(hit==Hold){panel.since=SDL_GetTicks64();panel.heldMovie=panel.movie;}
            return true;
        }
        return false;
    }
    void Draw(int w,int h,SDL_Window* window,bool feedback,bool active) {
        controls.clear();
        if(feedback || w<=0 || h<=0){Release();open=confirm=false;return;}
        if(!active)confirm=false;
        playing=active;
        if(width!=w || height!=h){
            context->SetDimensions({w,h});width=w;height=h;
        }
        float left=0,right=w,bottom=h;
        (void)window;
        unit=std::min({(right-left)/540.f,bottom/365.f,1.15f});
        if(unit<=0)return;
        float s=unit,row=39*s,tab=32*s,col=138*s;
        float mid=std::clamp(settings.height*h,row*.6f,bottom-row*.6f);
        float anchor=std::clamp(settings.position*w-tab*.5f,left+3*s,right-tab-3*s);
        bool rtl=anchor+tab+2*col+3*s>right;
        std::string html;
        auto add=[&](Action action,float x,float y,float a,float b,std::string label,bool on=false,bool toggle=false){
            if(action!=None)controls.push_back({action,x,y,a,b});
            // Register the full hit target even after the smaller icon fades.
            std::string hintStyle;
            if(action==Hold && !panel.movie){
                const auto opacity=panel.since?1.f:storyHint.Opacity(SDL_GetTicks64()/1000.);
                if(opacity<=0)return;
                x+=a*.25f;y+=b*.25f;a*=.5f;b*=.5f;
                hintStyle="opacity:"+std::to_string(opacity)+";";
            }
            auto px=[](float v){return std::to_string(int(std::round(v)))+"px;";};
            std::string style=action==Block?"notice":on || (action!=None && panel.pressed==action)?"active":"";
            if(toggle)style+=" toggle";
            html+="<div class='"+style+"' style='"+hintStyle+"left:"+px(x)+"top:"+px(y)+"width:"+px(a)+
                "height:"+px(b)+"line-height:"+px(b-2)+"font-size:"+px((hintStyle.empty()?16:12)*s)+"'>"+label+"</div>";
        };
        float statsLeft=left+12*s;
        bool showTab=!panel.movie;
#ifdef PAL4_DESKTOP_MACOS
        showTab=showTab && !settings.hideArrow;
#endif
        if(showTab)add(Tab,anchor,mid-tab*.5f,tab,tab,rtl==open?"&gt;":"&lt;",
            panel.lock || panel.chase || panel.lethal);
        if(open && !panel.movie){
            const bool debug=settings.debug && active;
            float x=std::max(left,rtl?anchor-2*col-3*s:anchor+tab+3*s);
            const int rows=confirm?2:debug?8:5;
            float y=std::clamp(mid-row,4*s,bottom-rows*row-4*s);
            // On a compact viewport, or after dragging the tab upward, the
            // frame graph must not obscure the menu or its hit targets.
            const float statsBottom=(12+(settings.fps?24:0)+(settings.graph?52:0))*s;
            if(std::min(y,mid-tab*.5f)<statsBottom && std::min(x,anchor)<statsLeft+153*s){
                const float beside=std::max(x+2*col,anchor+tab)+8*s;
                if(beside+153*s<=right)statsLeft=beside;
                else statsLeft=right; // Neither side fits until the panel closes.
            }
            auto button=[&](Action action,int i,std::string title,bool on=false){
                add(action,x+(i%2)*col,y+(i/2)*row,col-2*s,row-2*s,title,on);
            };
            if(confirm){
                add(Block,x,y,2*col-2*s,row-2*s,"返回主界面？未存档进度会丢失");
                button(Cancel,2,"取消");button(Confirm,3,"确认返回");
            }else{
                const float shortcut=col-24*s;
                add(Feedback,x,y,shortcut-2*s,row-2*s,"问题反馈");
                add(Title,x+shortcut,y,shortcut-2*s,row-2*s,"返回主界面");
                add(Collapse,x+2*shortcut,y,46*s,row-2*s,"收起");
                // Only the parent is interactive. The square and tick are RmlUi
                // shapes, so the control needs no symbol font and scales with the text.
                auto toggle=[&](Action action,int i,bool on,const char* title,bool wide=false){
                    const char* mark=on
                        ? "<span class='box checked'><span class='short'/><span class='long'/></span>"
                        : "<span class='box'/>";
                    add(action,x+(i%2)*col,y+(i/2)*row,(wide?2:1)*col-2*s,row-2*s,
                        std::string(mark)+title,on,true);
                };
                toggle(Advance,2,settings.advance,"自动剧情推进",true);
                toggle(AutoSpeed,4,settings.speed,"自动10倍速",true);
                toggle(Fps,6,settings.fps,"显示帧率");
                toggle(Graph,7,settings.graph,"帧率曲线");
                toggle(Debug,8,settings.debug,!active?"调试功能（进入游戏后可用）":
                    debug?"调试功能 · 数值可写入存档":"调试功能",true);
                if(debug){
                    const float third=2*col/3;
                    add(HP,x,y+5*row,third-2*s,row-2*s,"精 +100");
                    add(Rage,x+third,y+5*row,third-2*s,row-2*s,"气 +100");
                    add(MP,x+2*third,y+5*row,third-2*s,row-2*s,"神 +100");
                    button(Money,12,"加钱 +1000");button(Lock,13,panel.lock?"取消锁血":"锁血 100",panel.lock);
                    toggle(Chase,14,panel.chase,"怪物不再追击");
                    toggle(Lethal,15,panel.lethal,"1击毙命");
                }
            }
            controls.push_back({Block,x,y,2*col,rows*row});
        }else if(panel.movie || panel.story){
            float x=right-86*s;
            if(rtl && mid<83*s)x-=tab;
            add(Hold,x,10*s,80*s,48*s,panel.since?
                std::to_string(std::min<Uint64>(100,(SDL_GetTicks64()-panel.since)/8))+"%":
                panel.movie?"长按跳过":"10×",panel.Held());
        }
        Sample();
        if((settings.fps || settings.graph) && statsLeft<right){
            float x=statsLeft,y=12*s;
            if(settings.fps){
                char text[48]="— FPS";
                if(!history.empty())std::snprintf(text,sizeof(text),"%.1f FPS",history.back());
                add(None,x,y,90*s,24*s,text);
                y+=24*s;
            }
            if(settings.graph){
                int ceiling=60;
                for(float value:history)ceiling=std::max(ceiling,int(std::ceil(value/30.f))*30);
                add(None,x,y,153*s,52*s,"");
                auto px=[](float v){return std::to_string(v)+"px;";};
                for(int tick=0;tick<3;++tick){
                    const float top=y+(7+19*tick)*s;
                    html+="<div style='border-width:0px;left:"+px(x+2*s)+"top:"+px(top-6*s)+
                        "width:"+px(23*s)+"height:"+px(12*s)+"font-size:"+px(10*s)+"'>"+
                        std::to_string(ceiling*(2-tick)/2)+"</div>";
                    html+="<div style='left:"+px(x+26*s)+"top:"+px(top)+"width:"+px(122*s)+"height:1px; border-width:0px;background-color:#69857e;'></div>";
                }
                for(size_t i=1;i<history.size();++i){
                    float dx=122*s/59,dy=(history[i-1]-history[i])*38*s/ceiling;
                    float ax=x+26*s+dx*(59-history.size()+i);
                    float ay=y+(45-history[i-1]*38/ceiling)*s;
                    html+="<div style='border-width:0px;background-color:#8ce6cc;left:"+px(ax)+
                        "top:"+px(ay)+"width:"+px(std::hypot(dx,dy)+1)+"height:"+px(1.7f*s)+
                        "transform-origin:0% 50%;transform:rotate("+std::to_string(std::atan2(dy,dx))+"rad);'></div>";
                }
            }
        }
        if(previous!=html){
            document->SetInnerRML(html);previous=std::move(html);context->Update();
        }
        context->Render();
    }
};
DesktopPanel::DesktopPanel() {
    panel={};debugQueue.Reset();
#ifndef PAL4_DESKTOP_MACOS
    settings={};
#endif
}
void DesktopPanel::Enable(const std::filesystem::path& saveRoot) {
#ifdef PAL4_DESKTOP_MACOS
    (void)saveRoot; // The native launcher already loaded its preferences.
#else
    preferences=saveRoot/"pal4-panel.cfg";
    std::ifstream in(preferences);
    if(in)settings=DesktopPanelSettings::Read(in);
#endif
    impl=std::make_unique<Impl>();
}
DesktopPanel::~DesktopPanel()=default;
bool DesktopPanel::HandleEvent(const SDL_Event& e,SDL_Window* window){return impl && impl->Event(e,window);}
void DesktopPanel::Draw(int w,int h,SDL_Window* window,bool feedback,bool active){
    if(impl)impl->Draw(w,h,window,feedback,active);
}
}
