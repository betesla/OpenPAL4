#pragma once
#include "app/mods/p0_bridge.h"
#include "core/mods/focus_policy.h"
#include "core/mods/story_cue.h"
#include "media/audio/focus_output.h"
#include "media/audio/scene_audio.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <cstring>
#include <optional>
#include <ostream>

namespace pal4::sdl_game {
class PlayerFocus {
    using Decision=mods::focus::Decision;
    SDL_Window* window_;
    std::ostream& log_;
    mods::focus::Window state_;
    std::optional<Decision> applied_;
    std::uint64_t revision_{};
    bool requestedHint_{},ownedHint_{},warned_{};
    std::optional<std::string> oldHint_;
    inline static std::atomic_bool installed_{};
    // No player pointer crosses the mixer callback. SDL may close and reopen
    // the device on suspend, which also destroys all registered effects.
    static void SDLCALL silence(int,void* stream,int size,void*) noexcept {
        if(size>0 && audio::mutedByFocus.load(std::memory_order_relaxed))
            std::memset(stream,0,static_cast<std::size_t>(size));
    }
    static void SDLCALL removed(int,void*) noexcept {installed_=false;}
    void audioGate(bool mute){
        audio::mutedByFocus=mute;
        if(!mute){
            if(installed_.exchange(false))Mix_UnregisterEffect(MIX_CHANNEL_POST,&silence);
            return;
        }
        if(installed_ || warned_)return;
        int rate{},channels{};Uint16 format{};
        if(!Mix_QuerySpec(&rate,&format,&channels))return;
        installed_=true;
        if(format!=AUDIO_S16SYS || !Mix_RegisterEffect(MIX_CHANNEL_POST,&silence,&removed,nullptr)){
            installed_=false;
            warned_=true;
            log_<<"presentation temporary mute unavailable: "<<Mix_GetError()<<std::endl;
        }
    }
    void hint(bool wanted){
#ifdef SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS
        if(wanted==requestedHint_)return;
        requestedHint_=wanted;
        const auto* key=SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS;
        const auto* value=SDL_GetHint(key);
        if(wanted){
            if(value)oldHint_=value;
            ownedHint_=SDL_SetHint(key,"0")==SDL_TRUE;
        }else{
            if(ownedHint_ && value && !std::strcmp(value,"0")){
                if(oldHint_)SDL_SetHint(key,oldHint_->c_str());
#if SDL_VERSION_ATLEAST(2,24,0)
                else SDL_ResetHint(key);
#else
                else SDL_SetHint(key,"auto");
#endif
            }
            oldHint_.reset();
            ownedHint_=false;
        }
#else
        (void)wanted;
#endif
    }
    void refresh(bool rawEvent){
        const auto& policy=mods::focus::current;
        if(!policy.active()){
            // The unmodified player forwards application and focus edges only.
            if(applied_ || rawEvent){
                const auto available=state_.focused && !state_.suspended;
                portable::SceneAudioFocus(available);
                story::StoryFocus(available);
            }
            if(applied_){applied_.reset();hint(false);audioGate(false);}
            return;
        }
        state_.exclusive=(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP)==SDL_WINDOW_FULLSCREEN;
        const auto decision=policy.evaluate(state_);
        audioGate(decision.mute);
        if(applied_ && *applied_==decision)return;
        if(!applied_ || applied_->transport!=decision.transport)portable::SceneAudioFocus(decision.transport);
        story::StoryFocus(decision.story);
        hint(decision.preventAutoMinimize);
        applied_=decision;
        log_<<"presentation focus story="<<decision.story<<" audio="<<decision.transport
            <<" mute="<<decision.mute<<" hold="<<decision.holdSimulation
            <<" inhibit="<<decision.preventAutoMinimize<<std::endl;
    }
public:
    PlayerFocus(SDL_Window* window,std::ostream& log):window_(window),log_(log){}
    ~PlayerFocus(){
        mods::focus::current={};
        hint(false);audioGate(false);
        if(applied_){portable::SceneAudioFocus(true);story::StoryFocus(true);}
    }
    void sync(){
        if(revision_!=mods::contentRevision){
            revision_=mods::contentRevision;
            warned_=false;
            mods::focus::current={};
            try{mods::focus::current=mods::focus::Mounted();}
            catch(const std::exception& error){log_<<"presentation focus unavailable: "<<error.what()<<std::endl;}
            if(mods::focus::current.active()){
                const auto flags=SDL_GetWindowFlags(window_);
                state_.focused=flags&SDL_WINDOW_INPUT_FOCUS;
                state_.minimized=flags&SDL_WINDOW_MINIMIZED;
            }
        }
        refresh(false);
    }
    bool held() const noexcept {return applied_ && applied_->holdSimulation;}
    void event(const SDL_Event& e){
        if(e.type==SDL_APP_WILLENTERBACKGROUND || e.type==SDL_APP_DIDENTERBACKGROUND)
            state_.suspended=true;
        else if(e.type==SDL_APP_DIDENTERFOREGROUND){
            state_.suspended=false;
            state_.focused=!mods::focus::current.active() || (SDL_GetWindowFlags(window_)&SDL_WINDOW_INPUT_FOCUS);
        }else if(e.type==SDL_WINDOWEVENT){
            if(e.window.windowID && e.window.windowID!=SDL_GetWindowID(window_))return;
            switch(e.window.event){
            case SDL_WINDOWEVENT_FOCUS_LOST:state_.focused=false;break;
            case SDL_WINDOWEVENT_FOCUS_GAINED:state_.focused=true;break;
            case SDL_WINDOWEVENT_MINIMIZED:state_.minimized=true;refresh(false);return;
            case SDL_WINDOWEVENT_MAXIMIZED:
            case SDL_WINDOWEVENT_RESTORED:state_.minimized=false;refresh(false);return;
            default:return;
            }
        }else return;
        refresh(true);
    }
};
} // namespace pal4::sdl_game
