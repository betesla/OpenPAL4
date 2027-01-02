#pragma once
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace pal4::sdl_game {
// Hidden pointer replays only. Exercise the same live command wheel and modal
// keyboard path as the player, without writing to the active party or inventory.
class TestCombatSelectors {
    unsigned panel_{},step_{},wait_{};
    static void Send(SDL_Event& event){
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("combat selector input rejected");
    }
    static void Key(SDL_Window* window,SDL_Keycode key){
        SDL_Event event{};
        event.type=SDL_KEYDOWN;event.key.windowID=SDL_GetWindowID(window);
        event.key.keysym.sym=key;event.key.keysym.scancode=SDL_GetScancodeFromKey(key);
        event.key.state=SDL_PRESSED;Send(event);
        event.type=SDL_KEYUP;event.key.state=SDL_RELEASED;Send(event);
    }
public:
    template<class Observation>
    bool Step(SDL_Window* window,const Observation& battle,
              const std::optional<std::array<float,2>>& attack,const char*& shot){
        if(panel_==3)return false;
        if(!battle.available || battle.system_phase!=4u || !battle.control_started || battle.target_active)
            return true;
        if(++wait_>90)throw std::runtime_error("combat selector did not open or close");
        if(step_==0){
            if(!attack || battle.selector.visible)return true;
            // Socket centres relative to the attack button in the 180dp wheel.
            constexpr float dx[]{-61.5f,0,61.5f},dy[]{-20.f,-64.5f,-20.f};
            int w{},h{};SDL_GetWindowSize(window,&w,&h);
            const float s=std::min(w/800.f,h/600.f);
            const int x=int(std::lround(w*.5f+((*attack)[0]-400+dx[panel_])*s));
            const int y=int(std::lround(h*.5f+((*attack)[1]-300+dy[panel_])*s));
            SDL_Event event{};event.type=SDL_MOUSEMOTION;event.motion.windowID=SDL_GetWindowID(window);
            event.motion.x=x;event.motion.y=y;Send(event);
            event={};event.type=SDL_MOUSEBUTTONDOWN;event.button.windowID=SDL_GetWindowID(window);
            event.button.x=x;event.button.y=y;event.button.button=SDL_BUTTON_LEFT;
            event.button.state=SDL_PRESSED;Send(event);
            event.type=SDL_MOUSEBUTTONUP;event.button.state=SDL_RELEASED;Send(event);
        }else if(step_==19){
            if(battle.selector.visible)return true;
            ++panel_;step_=wait_=0;
            return true;
        }else{
            if(!battle.selector.visible)return true;
            constexpr const char* opened[]{"combat-items.bmp","combat-magic.bmp","combat-stunt.bmp"};
            constexpr const char* moved[]{"combat-items-scroll.bmp","combat-magic-row.bmp","combat-stunt-row.bmp"};
            constexpr const char* changed[]{"combat-items-tab.bmp","combat-magic-tab.bmp"};
            if(step_==1)shot=opened[panel_];
            if(step_>=2 && step_<=9)Key(window,SDLK_DOWN);
            if(step_==10)shot=moved[panel_];
            if(panel_<2){
                // In the M05/1 fixture, Auxiliary and Wind are both available.
                int w{},h{};SDL_GetWindowSize(window,&w,&h);
                const float s=std::min(w/800.f,h/600.f);
                const int x=int(std::lround(w*.308125f+((panel_?212:130)-156.5f)*s));
                const int y=int(std::lround(h*.5f-104.f*s));
                if(step_==11){
                    SDL_Event e{};e.type=SDL_MOUSEMOTION;e.motion.windowID=SDL_GetWindowID(window);
                    e.motion.x=x;e.motion.y=y;Send(e);
                }
                if(step_==12)shot=panel_?"combat-magic-hover.bmp":"combat-items-hover.bmp";
                if(step_==13 || step_==15){
                    SDL_Event e{};e.type=step_==13?SDL_MOUSEBUTTONDOWN:SDL_MOUSEBUTTONUP;
                    e.button.windowID=SDL_GetWindowID(window);e.button.button=SDL_BUTTON_LEFT;
                    e.button.x=x;e.button.y=y;e.button.state=step_==13?SDL_PRESSED:SDL_RELEASED;
                    Send(e);
                }
                if(step_==14)shot=panel_?"combat-magic-pressed.bmp":"combat-items-pressed.bmp";
                if(step_==16)shot=changed[panel_];
                if(step_==17)Key(window,SDLK_LEFT);
            }
            if(step_==18)Key(window,SDLK_ESCAPE);
        }
        ++step_;
        return true;
    }
};
}
