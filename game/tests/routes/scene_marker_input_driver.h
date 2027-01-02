#pragma once
#include "../../ui/rmlui/rmlui_player_views.h"
#include "core/session/game_session.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <ostream>
#include <stdexcept>

namespace pal4::sdl_game {
class SceneMarkerInputDriver final {
    SDL_Window* window_;std::ostream& log_;unsigned phase_{},wait_{};std::size_t initial_{};
    static std::size_t Markers(portable::ChapterHost& host){
        return host.scene_renderer->DynamicWorldActorCount();
    }
    void Push(SDL_Event& e){if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Marker test SDL input rejected");}
    void Key(){SDL_Event e{};e.type=SDL_KEYDOWN;e.key.windowID=SDL_GetWindowID(window_);e.key.state=SDL_PRESSED;e.key.keysym.sym=SDLK_v;e.key.keysym.scancode=SDL_SCANCODE_V;Push(e);e.type=SDL_KEYUP;e.key.state=SDL_RELEASED;Push(e);}
    void Click(std::array<float,2> point){
        int w{},h{};SDL_GetWindowSize(window_,&w,&h);const float scale=std::min(w/800.f,h/600.f);
        if(scale<=0)throw std::logic_error("Marker test viewport unavailable");
        const int x=int(std::lround((w-800*scale)*.5f+point[0]*scale)),y=int(std::lround((h-600*scale)*.5f+point[1]*scale));
        SDL_Event e{};e.type=SDL_MOUSEMOTION;e.motion.windowID=SDL_GetWindowID(window_);e.motion.x=x;e.motion.y=y;Push(e);
        e={};e.type=SDL_MOUSEBUTTONDOWN;e.button.windowID=SDL_GetWindowID(window_);e.button.button=SDL_BUTTON_LEFT;e.button.state=SDL_PRESSED;e.button.x=x;e.button.y=y;Push(e);
        e.type=SDL_MOUSEBUTTONUP;e.button.state=SDL_RELEASED;Push(e);
    }
public:
    SceneMarkerInputDriver(SDL_Window* window,std::ostream& log):window_(window),log_(log){if(!window)throw std::invalid_argument("Marker test window");}
    bool Done()const noexcept{return phase_==5;}
    bool AwaitingCollapse()const noexcept{return phase_==3;}
    void Tick(bool ready,portable::ChapterHost& host,RmlChapterUi& ui){
        if(Done()||!ready)return;
        if(++wait_>300)throw std::runtime_error("Marker test did not observe the expected world/effect state");
        if(phase_==0){initial_=Markers(host);Key();phase_=1;wait_=0;return;}
        const auto count=Markers(host);const auto effects=host.effect_playback->ActiveCount("M_001");
        if(phase_==1){if(count<initial_+1||!effects)return;log_<<"test Marker V world="<<count<<" M_001="<<effects<<std::endl;Click(ui.HudMarkerButtonCenter());phase_=2;wait_=0;return;}
        if(phase_==2){
            if(count<initial_+2||!effects||!ui.HudMinimapVisible())return;
            log_<<"test Marker mouse world="<<count<<" M_001="<<effects<<std::endl;
            Click(ui.HudMinimapButtonCenter());phase_=3;wait_=0;return;
        }
        if(phase_==3){
            if(ui.HudMinimapVisible())return;
            Click(ui.HudMinimapButtonCenter());phase_=4;wait_=0;return;
        }
        if(phase_==4 && ui.HudMinimapVisible()){
            log_<<"test Minimap mouse collapsed and expanded via BtnMinimap"<<std::endl;phase_=5;
        }
    }
};
}
