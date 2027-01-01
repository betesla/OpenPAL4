#pragma once
#include "app/mods/p0_bridge.h"
#include "app/sdl/sdl_gamepad.h"
#include "core/mods/controller_policy.h"
#include "core/session/controller_navigation.h"
#include <algorithm>
#include <cmath>
#include <ostream>

namespace pal4::sdl_game {
// Consumes semantic pad edges, never keyboard or the virtual pad's touch edges.
class ControllerContext {
    using Sector=modern::GamepadCombatWheelSector;
    using Xbox=modern::Xbox360Button;
    std::uint64_t revision{};
    std::uint32_t lastActivity{};
    bool cursorOwned{},wheel{},defend{},distance{},yHeld{},thumbHeld{};
    Sector sector{};
    std::array<bool,modern::kXbox360ButtonCount> previous{};
    modern::GamepadCombatSubstitutionState swap{};
    modern::ControllerNavigation navigation{};
    bool waitForRelease{};
    mods::input::ControllerLease& lease=mods::input::controllerLease;
    SDL_JoystickID instance{-1};
    static int axis(float v){return int(std::lround(std::clamp(v,-1.f,1.f)*32767.f));}
    static constexpr unsigned id(Xbox b){return unsigned(b);}
public:
    ~ControllerContext(){lease={};}
    void reset(){
        cursorOwned=wheel=defend=distance=yHeld=thumbHeld=false;
        sector=Sector::none;swap={};previous={};navigation={};waitForRelease=false;instance=-1;
        lease.connected=lease.guiding=false;
    }
    void sync(std::ostream& out){
        if(revision==mods::contentRevision)return;
        reset();revision=mods::contentRevision;lease={};
        try{
            lease.policy=mods::input::MountedController();
            const auto& p=lease.policy;
            if(p.attached)out<<"controller mounted modern="<<p.modern<<" run="<<p.run<<" fast="<<p.fast
                <<" degrees="<<p.sensitivity<<" reverse="<<p.invertX<<','<<p.invertY<<" preserve="<<p.preserveMode<<std::endl;
        }catch(const std::exception& e){out<<"controller mount failed: "<<e.what()<<std::endl;}
    }
    bool mouse(const SDL_Event& e,std::uint32_t now){
        if(!lease.policy.attached)return true;
        if(cursorOwned && e.type==SDL_MOUSEMOTION && now-lastActivity<lease.policy.cursorDelay)return false;
        cursorOwned=false;return true;
    }
    void activity(std::uint32_t now){cursorOwned=true;lastActivity=now;}
    void blur(){
        if(lease.policy.attached){
            const bool held=lease.connected;
            reset();
            waitForRelease=held;
        }
    }
    bool ownsShortcuts()const{return lease.policy.attached && lease.policy.shortcuts;}
    template<class C>
    bool readable(C& device,const SemanticGamepadFrame& pad,bool focused){
        if(!lease.policy.attached)return true;
        if(!focused || !device.Active()){
            reset();
            waitForRelease=!focused && device.Active();
            return false;
        }
        if(waitForRelease){
            const bool held=pad.up || pad.down || pad.left || pad.right ||
                pad.confirm.held || pad.cancel.held || pad.secondary.held ||
                pad.previous_page.held || pad.next_page.held || pad.previous_category.held ||
                pad.next_category.held || pad.switch_leader.held || std::abs(pad.x)>.25f ||
                std::abs(pad.y)>.25f || device.Button(SDL_CONTROLLER_BUTTON_Y,3) ||
                device.Button(SDL_CONTROLLER_BUTTON_RIGHTSTICK,9) ||
                device.Button(SDL_CONTROLLER_BUTTON_START,7) || device.Button(SDL_CONTROLLER_BUTTON_BACK,6);
            waitForRelease=held;
            return false;
        }
        return true;
    }
    bool enabled()const{return lease.policy.attached && lease.connected;}
    bool field()const{return enabled() && lease.policy.shortcuts;}
    bool marker(bool pressed)const{return field() && pressed;}
    bool skill()const{return field() && defend;}
    template<class C,class Receiver>
    void sample(C& controller,SemanticGamepadFrame& pad,bool readable,bool combat,modern::PadView view,
                Receiver* receiver,std::uint32_t now,bool& up,bool& down,bool& left,bool& right,
                std::array<bool,4>& systemHeld){
        if(!lease.policy.attached)return;
        if(!readable)return;
        if(instance!=controller.Instance())reset();
        lease.connected=true;lease.guiding=false;
        instance=controller.Instance();
        auto held=controller.Button(SDL_CONTROLLER_BUTTON_Y,3);
        defend=held && !yHeld;yHeld=held;
        held=controller.Button(SDL_CONTROLLER_BUTTON_RIGHTSTICK,9);
        distance=held && !thumbHeld;thumbHeld=held;
        if(lease.policy.swap){
            std::array<bool,modern::kXbox360ButtonCount> raw{};
            raw[id(Xbox::x)]=pad.secondary.held;raw[id(Xbox::a)]=pad.confirm.held;raw[id(Xbox::b)]=pad.cancel.held;
            raw[id(Xbox::left_trigger)]=pad.previous_category.held;
            const auto plan=modern::BuildGamepadCombatSubstitutionPlan(combat,raw,previous,swap);
            previous=raw;
            const auto filter=[&](GamepadButton& button,Xbox name){
                if(raw[id(name)] && !plan.buttons[id(name)])button={};
            };
            filter(pad.secondary,Xbox::x);filter(pad.confirm,Xbox::a);
            filter(pad.cancel,Xbox::b);filter(pad.previous_category,Xbox::left_trigger);
            if(plan.slot>=0 && receiver)(void)receiver->DispatchSubstitution(unsigned(plan.slot));
        }
        const bool action=lease.policy.wheel && combat && receiver && receiver->AttackButtonCenter().has_value();
        if(action){
            if(!wheel)sector=Sector::none;
            view=modern::PadView::wheel;
        }else{
            wheel=false;sector=Sector::none;
        }
        const auto stick=modern::BuildGamepadAnalogStick(axis(pad.x),axis(pad.y),7849);
        navigation.update(view,pad,modern::BuildGamepadUiNavigationAxes(stick),now,
                          up,down,left,right,systemHeld);
    }
    template<class Receiver,class Key>
    bool combat(Receiver* receiver,const SemanticGamepadFrame& pad,Key key){
        if(!enabled() || !receiver || !lease.policy.wheel || !receiver->AttackButtonCenter())return false;
        if(defend){(void)receiver->DispatchDefendShortcut();return true;}
        if(pad.secondary.pressed){(void)receiver->DispatchAttackShortcut();return true;}
        const auto stick=modern::BuildGamepadAnalogStick(axis(pad.x),axis(pad.y),7849);
        const auto next=modern::SelectGamepadCombatWheelSector(stick,sector);
        if(next!=sector || (!wheel && next==Sector::none)){
            constexpr unsigned codes[]{200,208,203,205};
            const auto plan=modern::BuildGamepadCombatWheelNavigationPlan(next);
            for(std::size_t i=0;i<plan.count;++i)key(codes[unsigned(plan.directions[i])]);
        }
        sector=next;wheel=true;
        return false;
    }
    template<class Host>
    void move(Host& h,bool allowed,const SemanticGamepadFrame& pad,float& x,float& y){
        if(!enabled())return;
        lease.guiding=allowed && (pad.x!=0 || pad.y!=0);
        if(!allowed)return;
        if(distance && field() && h.game_camera){
            const auto before=h.game_camera->Pose().requested_distance;
            h.game_camera->Orbit(0,0,1);
            if(h.game_camera->Pose().requested_distance==before)h.game_camera->Orbit(0,0,-4);
        }
        if(!lease.policy.modern){
            const auto d=modern::BuildGamepadDigitalAxes(axis(pad.x),axis(pad.y),7849);
            x=float(d.right)-float(d.left);y=float(d.up)-float(d.down);
        }else{x=pad.x;y=pad.y;}
    }
};
}
