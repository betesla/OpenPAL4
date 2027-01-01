#pragma once
#include "app/mods/field_services.h"
#include "app/mods/p0_bridge.h"
#include "app/sdl/drive_contact.h"
#include "core/session/field_guidance.h"
#include "core/session/game_session.h"
#include <SDL.h>

namespace pal4::sdl_game {
class PlayerDrive final : public portable::FieldGuidance, public DriveContact {
    using Host=portable::ChapterHost;
    using Gesture=mods::steering::Gesture;
    Host& h;
    Gesture gesture;
    std::optional<mods::steering::Policy> policy;
    std::uint64_t clock{},scene{};
    std::uint32_t actor{};
    float lastX{};
    bool mouse{},finger{},relative{},right{};
    bool arm(float x,float y,float w,float height){
        if(active!=this || !policy || right || mouse || finger || !h.game_camera ||
            !h.controller.State().actor || w<=0 || height<=0 ||
            (current && current!=this) || !gesture.begin(*policy,x/w,y/height,clock))return false;
        lastX=x;actor=*h.controller.State().actor;
        scene=h.scene_load_generation;current=this;return true;
    }
    void unlock() noexcept {
        if(relative)SDL_SetRelativeMouseMode(SDL_FALSE);
        relative=false;
    }
    void release(){
        gesture.release(*policy);
        if(gesture.phase==Gesture::turn)
            h.trace<<"pointer-drive tap degrees="<<gesture.remaining<<std::endl;
        else cancel();
    }
public:
    explicit PlayerDrive(Host& host):h(host){}
    ~PlayerDrive()override{cancel();}
    void reset()noexcept{
        cancel();policy.reset();right=false;
        if(active==this)active=nullptr;
    }
    void mount(){
        reset();
        if(auto src=mods::GetContent("rules/input/pointer-drive")){
            policy=mods::CheckPointerDrive(nlohmann::json::parse(src->text));
            h.trace<<"pointer-drive owner="<<src->package<<" hold="<<policy->wait<<std::endl;
        }
    }
    bool installed()const{return policy.has_value();}
    void allow(bool on,std::uint64_t time){
        clock=time;
        if(!installed())return;
        right=(SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON_RMASK)!=0;
        if(!on || right){
            if(active==this)active=nullptr;
            cancel();return;
        }
        active=this;
        if(current==this && (scene!=h.scene_load_generation || h.controller.State().actor!=actor))cancel();
    }
    void cancel()noexcept override{
        if(current==this)current=nullptr;
        gesture={};mouse=finger=false;unlock();
    }
    bool begin(float x,float y,float width,float height)override{
        if(!arm(x,y,width,height))return false;
        finger=true;return true;
    }
    void touch(float dx,bool up)override{
        if(!finger)return;
        gesture.move(*policy,dx);
        if(up){finger=false;release();}
    }
    void revoke()noexcept override{if(finger)cancel();}
    bool point(const SDL_Event& e,int w,int height){
        if(e.type!=SDL_MOUSEBUTTONDOWN || e.button.button!=SDL_BUTTON_LEFT ||
           e.button.which==SDL_TOUCH_MOUSEID || !arm(float(e.button.x),float(e.button.y),float(w),float(height)))return false;
        mouse=true;return true;
    }
    bool observe(const SDL_Event& e){
        if(!policy)return false;
        if(e.type==SDL_APP_WILLENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST ||
                                         (e.window.event==SDL_WINDOWEVENT_LEAVE && !relative)))){
            right=false;cancel();return false;
        }
        if((e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) && e.button.button==SDL_BUTTON_RIGHT){
            right=e.type==SDL_MOUSEBUTTONDOWN;
            if(right)cancel();
        }
        if(e.type==SDL_KEYDOWN){
            switch(e.key.keysym.sym){
                case SDLK_UP:case SDLK_DOWN:case SDLK_LEFT:case SDLK_RIGHT:
                case SDLK_w:case SDLK_a:case SDLK_s:case SDLK_d:case SDLK_ESCAPE:cancel();break;
            }
        }
        if(mouse && e.type==SDL_MOUSEMOTION && e.motion.which!=SDL_TOUCH_MOUSEID){
            const float dx=relative?float(e.motion.xrel):e.motion.x-lastX;
            lastX=float(e.motion.x);
            gesture.move(*policy,dx);return true;
        }
        if(mouse && e.type==SDL_MOUSEBUTTONUP && e.button.which!=SDL_TOUCH_MOUSEID &&
           e.button.button==SDL_BUTTON_LEFT){
            mouse=false;release();return true;
        }
        return false;
    }
    bool advance(Host& host,float dt)override{
        if(!policy || &host!=&h || !(dt>0) || !std::isfinite(dt) || scene!=h.scene_load_generation || !h.game_camera ||
           h.controller.State().actor!=actor || !h.free_movement || right || active!=this){
            cancel();return false;
        }
        const auto prior=gesture.phase;
        const float step=gesture.advance(*policy,clock,dt);
        const bool drive=gesture.phase==Gesture::drive;
        if(drive && prior!=gesture.phase){
            if(mouse && !SDL_GetRelativeMouseMode())relative=SDL_SetRelativeMouseMode(SDL_TRUE)==0;
            h.trace<<"pointer-drive hold degrees="<<step+gesture.remaining<<" touch="<<finger<<std::endl;
        }
        if(gesture.phase==Gesture::idle)cancel();
        if(!step && !drive)return false;
        if(!h.controller.State().enabled || !h.controller.State().input.event_mode ||
           actor!=h.players.Leader()){cancel();return false;}
        // Positive device X turns right; the game projects camera right on
        // the negative X axis, as in ModernGamepadCameraDelta.
        if(step)h.game_camera->Orbit(-step,0,0);
        const auto f=h.game_camera->Pose().forward;
        const float size=std::hypot(f[0],f[2]);
        if(!(size>.0001f)){cancel();return false;}
        auto rotation=h.players.Slots().at(actor).rotation;
        rotation[1]=std::atan2(f[0],f[2])*57.295779513f;
        if(rotation[1]<0)rotation[1]+=360.f;
        h.players.SetRotation(actor,rotation);
        if(!drive)return false;
        return h.free_movement->AdvanceKeyboard({f[0]/size,0,f[2]/size},dt);
    }
};
}
