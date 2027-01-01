// Android test only. Replay the real RML hit coordinates captured from the
// frozen player through the mobile adapter, including both button scales.
#define SDL_MAIN_HANDLED
#include "touch_controls.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace pal4::sdl_game;
int main(int argc,char** argv){
    if(argc!=5)return 1;
    const int width=std::atoi(argv[1]),height=std::atoi(argv[2]);
    const TouchControlPoint center{float(std::atoi(argv[3])),float(std::atoi(argv[4]))};
    if(width<320 || height<240 || center.x<0 || center.y<0 ||
       center.x>=width || center.y>=height)return 2;
    for(bool large:{false,true}){
        TouchControls controls(large);
        controls.Configure(width,height,TouchControlMode::combat);
        auto tap=[&](TouchControlPoint point,bool assisted){
            SDL_Event event{};
            event.tfinger.touchId=35;
            event.tfinger.fingerId=17;
            event.tfinger.x=(point.x+.1f)/width;
            event.tfinger.y=(point.y+.1f)/height;
            for(auto type:{SDL_FINGERDOWN,SDL_FINGERUP}){
                event.type=type;
                if(!controls.Handle(event,false,assisted?std::optional{point}:std::nullopt))return false;
            }
            return true;
        };
        if(!tap(center,true))return 3;
        SDL_Event out{};
        for(auto type:{SDL_MOUSEBUTTONDOWN,SDL_MOUSEBUTTONUP})
            if(!controls.PopPointer(out) || out.type!=type || out.button.which!=SDL_TOUCH_MOUSEID ||
               out.button.x!=int(center.x) || out.button.y!=int(center.y))return 4;
        if(controls.PopPointer(out))return 5;
        for(auto button:{TouchButton::x,TouchButton::a,TouchButton::b}){
            if(!tap(controls.Layout().buttonCenters[int(button)],false) ||
               !controls.TakePress(button) || controls.TakePress(button) || controls.Held(button))return 6;
        }
    }
    std::puts("PASS pointer + X/A/B, two scales");
}
