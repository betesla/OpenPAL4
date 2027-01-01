#pragma once

#include "app/mods/p0_bridge.h"
#include "core/mods/ui_system.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <set>

namespace pal4::sdl_game {
inline thread_local std::function<void(std::string_view,std::string_view,std::int32_t)> signedUiObserver;
// Immediate bindings are separate from legacy on-release UI shortcuts.
// Track each pressed key until release, even if a scene switch hid its panel.
class PressKeys {
    std::set<SDL_Keycode> held_;
    static std::string Name(SDL_Keycode key){
        if(key>=SDLK_F1 && key<=SDLK_F12)return "F"+std::to_string(key-SDLK_F1+1);
        if(key>='a' && key<='z')key+='A'-'a';
        if(key<32 || key>126)return {};
        return std::string(1,static_cast<char>(key));
    }
public:
    void Cancel(){held_.clear();}
    bool Route(const SDL_Event& e,const mods::ui::System& system,bool available,const mods::ui::Action& action){
        if(e.type==SDL_KEYUP)return held_.erase(e.key.keysym.sym)!=0;
        if(e.type!=SDL_KEYDOWN && e.type!=SDL_TEXTINPUT)return false;
        const bool text=e.type==SDL_TEXTINPUT;
        if(!text && held_.contains(e.key.keysym.sym))return true;
        if(!available)return false;
        if(text && (!e.text.text[0] || e.text.text[1]))return false; // IME/paste
        if(!text && (e.key.keysym.mod&KMOD_CTRL) &&
           (e.key.keysym.sym==SDLK_F10 || e.key.keysym.sym==SDLK_u))return false;
        const auto key=Name(text?SDL_Keycode(e.text.text[0]):e.key.keysym.sym);
        if(!mods::ui::IsPressKey(key))return false;
        const auto binding="press:"+key;
        for(const auto& panel:system.Panels())for(const auto& c:panel.controls){
            if(!mods::ui::Label(panel,c) ||
               std::find(c.bindings.begin(),c.bindings.end(),binding)==c.bindings.end())continue;
            if(!text && !e.key.repeat){
                held_.insert(e.key.keysym.sym);
                action(panel.owner,c.handler,c.value);
            }
            return true;
        }
        return false;
    }
};

struct PanelAction {
    mods::ui::Action observer;
    mods::ui::Feedback feedback;
    PressKeys keys;
    static std::uint64_t Now(){
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }
    void operator()(std::string_view owner,std::string_view method,std::int32_t value){
        if(observer){observer(owner,method,value);return;}
        const auto revision=mods::contentRevision;
        auto result=mods::InvokeUiAction(owner,method,value);
        if(result && revision==mods::contentRevision){
            feedback.Commit(owner,method,*result,Now());
            if(signedUiObserver)signedUiObserver(owner,method,*result);
        }
    }
};
} // namespace pal4::sdl_game
