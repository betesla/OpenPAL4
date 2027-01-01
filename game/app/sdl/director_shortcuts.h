#pragma once
#include "core/mods/battle_port.h"
#include <SDL.h>

namespace pal4::sdl_game {
// Use SDL's physical state for modifier chords. The normal native action
// routing still handles every unbound key, including mandatory Escape.
struct DirectorShortcuts {
    SDL_JoystickID device{-1};
    unsigned triggers{};
    void clear() noexcept { device=-1;triggers=0; }
    bool route(const mods::BattleBindings& bindings,const SDL_Event& e,mods::BattlePort& port){
        const auto send=[&](std::string_view name) {
            const auto it=bindings.commands.find(name);
            if(it==bindings.commands.end())return false;
            port.input(it->second);return true;
        };
        if(e.type==SDL_KEYDOWN && !e.key.repeat){
            const auto sym=e.key.keysym.sym;
            if(sym==SDLK_LSHIFT || sym==SDLK_RSHIFT)return send("Shift");
            if(sym>=SDLK_a && sym<=SDLK_z){
                const char c=char('A'+sym-SDLK_a);
                return send(std::string_view(&c,1));
            }
        }
        if(e.type!=SDL_CONTROLLERBUTTONDOWN && e.type!=SDL_CONTROLLERAXISMOTION)return false;
        if(!bindings.gamepad)return true;
        if(e.type==SDL_CONTROLLERAXISMOTION){
            const auto axis=e.caxis.axis;
            if(axis!=SDL_CONTROLLER_AXIS_TRIGGERLEFT && axis!=SDL_CONTROLLER_AXIS_TRIGGERRIGHT)return false;
            if(device!=e.caxis.which){clear();device=e.caxis.which;}
            const unsigned bit=axis==SDL_CONTROLLER_AXIS_TRIGGERLEFT?1u:2u;
            const auto before=triggers;
            if(e.caxis.value>=17000)triggers|=bit;
            else if(e.caxis.value<10000)triggers&=~bit;
            return triggers==3 && before!=3 && send("Pad.lt+rt");
        }
        const auto key=static_cast<SDL_GameControllerButton>(e.cbutton.button);
        const auto* raw=SDL_GameControllerGetStringForButton(key);
        if(!raw)return false;
        const std::string button(raw);
        if(auto* pad=SDL_GameControllerFromInstanceID(e.cbutton.which)){
            if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>=17000 &&
               send("Pad.rt+"+button))return true;
            if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>=17000 &&
               send("Pad.lt+"+button))return true;
            if(key!=SDL_CONTROLLER_BUTTON_RIGHTSHOULDER && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
               && send("Pad.rb+"+button))return true;
            if(key!=SDL_CONTROLLER_BUTTON_LEFTSHOULDER && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
               && send("Pad.lb+"+button))return true;
        }
        return send("Pad."+button);
    }
};
} // namespace pal4::sdl_game
