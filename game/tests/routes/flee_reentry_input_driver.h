#pragma once
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <ostream>
#include <stdexcept>

namespace pal4::sdl_game {
// Read-only observations from actual Combat and UI owners; this driver only
// injects ordinary SDL input. The first battle is driven by TestCombatInputs.
struct FleeReentryObservation {
    int application_state{};
    bool combat_request_assigned{},combat_available{},runtime_failed{},tutorial_visible{};
    bool control_started{},target_active{},target_valid{};
    unsigned system_phase{},control_actor{};
    // Source 800x600 button center, obtained from AttackButtonCenter().
    std::optional<std::array<float,2>> attack_button_center;
    bool field_invincible{};
    float field_invincibility_seconds{};
};
class FleeReentryInputDriver final {
    enum class Phase {first_battle,field,reentry,action,target,commit,done};
    SDL_Window* window_{};std::ostream& log_;Phase phase_{Phase::first_battle};
    bool fled_{};std::uint32_t frame_{},phase_frame_{};unsigned actor_{};
    std::optional<bool> last_invincible_;
    void Transition(Phase phase,const char* name){phase_=phase;phase_frame_=frame_;log_<<"{\"flee_reentry\":\""<<name<<"\",\"frame\":"<<frame_<<"}\n";log_.flush();}
    void ObserveFieldInvincibility(const FleeReentryObservation& o){
        if(o.application_state!=1 || o.combat_request_assigned)return;
        if(last_invincible_==o.field_invincible && (frame_-phase_frame_)%30u!=0u)return;
        last_invincible_=o.field_invincible;
        log_<<"{\"flee_reentry\":\"field_invincibility\",\"frame\":"<<frame_
            <<",\"active\":"<<(o.field_invincible?"true":"false")
            <<",\"remaining_seconds\":"<<o.field_invincibility_seconds<<"}\n";
        log_.flush();
    }
    void Key(SDL_Keycode key){
        SDL_Event event{};event.type=SDL_KEYDOWN;event.key.windowID=SDL_GetWindowID(window_);event.key.state=SDL_PRESSED;
        event.key.keysym.sym=key;event.key.keysym.scancode=SDL_GetScancodeFromKey(key);
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("flee reentry SDL keydown rejected");
        event.type=SDL_KEYUP;event.key.state=SDL_RELEASED;
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("flee reentry SDL keyup rejected");
    }
    void Click(std::array<float,2> point){
        int width{},height{};SDL_GetWindowSize(window_,&width,&height);
        const float scale=std::min(width/800.f,height/600.f);
        if(scale<=0)throw std::logic_error("flee reentry viewport unavailable");
        const int x=int(std::lround((width-800.f*scale)*.5f+point[0]*scale));
        const int y=int(std::lround((height-600.f*scale)*.5f+point[1]*scale));
        SDL_Event event{};event.type=SDL_MOUSEMOTION;event.motion.windowID=SDL_GetWindowID(window_);event.motion.x=x;event.motion.y=y;
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("flee reentry SDL mouse move rejected");
        event={};event.type=SDL_MOUSEBUTTONDOWN;event.button.windowID=SDL_GetWindowID(window_);event.button.button=SDL_BUTTON_LEFT;
        event.button.state=SDL_PRESSED;event.button.x=x;event.button.y=y;
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("flee reentry SDL mouse down rejected");
        event.type=SDL_MOUSEBUTTONUP;event.button.state=SDL_RELEASED;
        if(SDL_PushEvent(&event)!=1)throw std::runtime_error("flee reentry SDL mouse up rejected");
        log_<<"{\"event\":\"reentry_attack_pointer\",\"logical\":["<<point[0]<<','<<point[1]<<"],\"window\":["<<x<<','<<y<<"]}\n";log_.flush();
    }
public:
    FleeReentryInputDriver(SDL_Window* window,std::ostream& log):window_(window),log_(log){
        if(!window_)throw std::invalid_argument("flee reentry requires SDL window");
    }
    // Forward the live EndSequence observation; result 2 is flee.
    void ObserveEndSequence(unsigned result){if(phase_==Phase::first_battle && result==2u)fled_=true;}
    bool Done()const noexcept{return phase_==Phase::done;}
    void Tick(const FleeReentryObservation& o){
        if(Done())return;++frame_;
        if(o.runtime_failed)throw std::runtime_error("flee reentry runtime failure");
        if(frame_-phase_frame_>18000u)throw std::runtime_error("flee reentry phase timed out");
        switch(phase_){
        case Phase::first_battle:
            if(fled_ && o.application_state==1 && !o.combat_request_assigned){
                Transition(Phase::field,"returned_to_field");
                ObserveFieldInvincibility(o);
            }
            break;
        case Phase::field:
            ObserveFieldInvincibility(o);
            if(o.application_state==3 && o.combat_request_assigned)Transition(Phase::reentry,"second_encounter");
            break;
        case Phase::reentry:
            if(o.tutorial_visible){if((frame_-phase_frame_)%15u==1u)Key(SDLK_RETURN);break;}
            if(o.combat_available)Transition(Phase::action,"second_combat_ready");
            break;
        case Phase::action:
            if(o.tutorial_visible){if((frame_-phase_frame_)%15u==1u)Key(SDLK_RETURN);break;}
            if(o.combat_available && o.system_phase==4u && o.control_started && o.control_actor && !o.target_active && o.attack_button_center){
                actor_=o.control_actor;Click(*o.attack_button_center);Transition(Phase::target,"attack_clicked");
            }
            break;
        case Phase::target:
            if(o.target_active && o.target_valid){Key(SDLK_RETURN);Transition(Phase::commit,"target_confirmed");}
            break;
        case Phase::commit:
            if(!o.target_active && o.combat_available && (o.system_phase!=4u || o.control_actor!=actor_))Transition(Phase::done,"attack_dispatched");
            break;
        case Phase::done:break;
        }
    }
};
}
