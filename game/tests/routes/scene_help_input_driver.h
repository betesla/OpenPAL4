#pragma once
#include "../../ui/rmlui/rmlui_scene_help.h"
#include "core/saves/settings.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <utility>
#include <cmath>
#include <filesystem>
#include <ostream>
#include <stdexcept>
namespace pal4::sdl_game {
class SceneHelpInputDriver final {
    SDL_Window* window_;std::ostream& log_;std::filesystem::path settings_;unsigned phase_{},content_{};
    void Key(SDL_Keycode key){SDL_Event e{};e.type=SDL_KEYDOWN;e.key.windowID=SDL_GetWindowID(window_);e.key.state=SDL_PRESSED;e.key.keysym.sym=key;e.key.keysym.scancode=SDL_GetScancodeFromKey(key);if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Help test keydown");e.type=SDL_KEYUP;e.key.state=SDL_RELEASED;if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Help test keyup");}
    void Click(std::array<float,2> p){int w{},h{};SDL_GetWindowSize(window_,&w,&h);const float scale=std::min(w/800.f,h/600.f);if(scale<=0)throw std::logic_error("Help test viewport");const int x=int(std::lround((w-800*scale)*.5f+p[0]*scale)),y=int(std::lround((h-600*scale)*.5f+p[1]*scale));SDL_Event e{};e.type=SDL_MOUSEMOTION;e.motion.windowID=SDL_GetWindowID(window_);e.motion.x=x;e.motion.y=y;if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Help test mouse move");e={};e.type=SDL_MOUSEBUTTONDOWN;e.button.windowID=SDL_GetWindowID(window_);e.button.button=SDL_BUTTON_LEFT;e.button.state=SDL_PRESSED;e.button.x=x;e.button.y=y;if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Help test mouse down");e.type=SDL_MOUSEBUTTONUP;e.button.state=SDL_RELEASED;if(SDL_PushEvent(&e)!=1)throw std::runtime_error("Help test mouse up");}
    static void Check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
public:
    SceneHelpInputDriver(SDL_Window* window,std::ostream& log,std::filesystem::path settings):window_(window),log_(log),settings_(std::move(settings)){if(!window_)throw std::invalid_argument("Help test window");}
    bool Done()const noexcept{return phase_==5;}
    void Tick(bool ready,unsigned state,bool help_active,const SceneHelpSnapshot& view,const portable::Settings& settings,std::array<float,2> button){
        if(Done())return;
        if(phase_==0){if(!ready)return;Check(state==1 && !help_active,"Help test expected Scene");Click(button);phase_=1;return;}
        if(phase_==1){Check(state==10 && help_active && view.visible && !view.content_visible && view.topic_rows>0,"Help test did not enter topic modal");Key(SDLK_RETURN);phase_=2;return;}
        if(phase_==2){Check(state==10 && help_active && view.content_visible && view.content_rows>0 && view.content_id<256,"Help test content missing");content_=view.content_id;
            Check((settings.help_seen[content_/32]&(1u<<(content_%32)))!=0,"Help test live seen bit missing");
            Check(std::filesystem::exists(settings_),"Help test settings file missing");const auto persisted=portable::FileSettingsStore(settings_).Load();
            Check((persisted.help_seen[content_/32]&(1u<<(content_%32)))!=0,"Help test persisted seen bit missing");Key(SDLK_ESCAPE);phase_=3;return;}
        if(phase_==3){Check(state==10 && help_active && view.visible && !view.content_visible,"Help test content did not close");Key(SDLK_ESCAPE);phase_=4;return;}
        if(phase_==4){if(help_active)return;Check(state==1 && !view.visible,"Help test did not restore Scene");log_<<"test Help HUD/modal/read/return passed id="<<content_<<std::endl;phase_=5;}
    }
};
}
