#pragma once
#include "ui/game/native_modern_gamepad_ui.h"
#include <fstream>
#include <cstdlib>
#include <stdexcept>
#include <iostream>
namespace pal4::test {
class ModernGamepadUiProbe {
public:
    explicit ModernGamepadUiProbe(bool enabled):enabled_(enabled){}
    bool Ready(bool scene,bool system)const noexcept{return enabled_ && (started_ || scene || system);}
    void Tick(NativeModernGamepadUi& ui,bool scene,bool system,bool combat,
        const std::function<void(unsigned,bool)>& key){
        if(!Ready(scene,system))return;started_=true;
        const auto context=ui.Query(scene || combat,system,combat);
        modern::Sample sample;sample.connected=true;
        if(frame_==1)sample.buttons[9]=true; // Start -> F7
        if(frame_==2 && !system)throw std::runtime_error("gamepad Start did not enter actual System");
        if(frame_==3)sample.buttons[4]=true; // LB -> previous available main page
        if(frame_==4 && ui.Visible("SystemSetting/Root"))throw std::runtime_error("gamepad LB did not cycle actual enabled System page");
        if(frame_==5)sample.buttons[7]=true; // RT -> next available subpage
        if(frame_==7 || ((frame_==9 || frame_==11) && !scene))sample.buttons[1]=true; // Each fresh B follows the original Esc/back stack.
        if(frame_==12 && !scene)throw std::runtime_error("gamepad B did not close actual System");
        if(frame_==12)sample.buttons[9]=true; // OFF must ignore held Start.
        if(frame_==14)sample.dpad[0]=true; // D-pad up -> F1
        if(frame_==15 && (!system || !ui.Visible("roleStateWindow/Root")))throw std::runtime_error("gamepad D-pad did not open actual role page");
        if(frame_==16 || ((frame_==18 || frame_==20) && !scene))sample.buttons[1]=true;
        const auto output=input_.Update(frame_!=12,true,sample,context,frame_*17);
        std::cout<<"Gamepad UI probe: frame="<<frame_<<" scene="<<scene<<" system="<<system<<" context="<<static_cast<unsigned>(context.input)<<" actions="<<output.actions.size()<<'\n';
        ui.Dispatch(output,key);
        if(frame_==21){
            if(!scene)throw std::runtime_error("gamepad UI did not return to Scene");
            std::ofstream(std::getenv("PAL4_TEST_MODERN_GAMEPAD_UI"))<<"{\"passed\":true,\"frames\":22,\"scope\":\"actual CEGUI/System Start, enabled page cycle, subpage dispatch, B return, disabled Start, F1 role shortcut\"}\n";
            enabled_=false;PostQuitMessage(0);
        }
        ++frame_;
    }
private:
    bool enabled_{},started_{};unsigned frame_{};modern::Input input_;
};
}
