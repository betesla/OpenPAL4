#pragma once
#include "ui/game/native_modern_gamepad_ui.h"
#include "ui/game/native_puzzle_board.h"
#include "ui/game/native_puzzle_window.h"
#include <fstream>
#include <cstdlib>
#include <stdexcept>
#include <iostream>
namespace pal4::test {
// Exercise the first layout through the same reducer, adapter and global input
// handler as play. No real controller or writes to puzzle state are needed.
inline void VerifyPuzzleGamepad(NativeModernGamepadUi& ui,NativePuzzleWindow& puzzle,
    const std::function<void(unsigned,bool)>& key){
    modern::Input input;
    unsigned time{};
    const auto tick=[&](modern::Sample sample){
        sample.connected=true;
        const auto context=ui.Query(false,false,false);
        ui.Dispatch(input.Update(true,true,sample,context,time+=17),key);
        puzzle.RethrowEventError();
    };
    const auto press=[&](modern::Sample sample){tick(sample);tick({});};
    modern::Sample down,right,stick,a,b,lb,rb;
    down.dpad[1]=true;right.dpad[3]=true;stick.left_y=-32767;
    a.buttons[0]=true;b.buttons[1]=true;
    lb.buttons[4]=true;rb.buttons[5]=true;
    tick({});
    press(down);press(down);press(right); // 1 -> 2 -> 4 -> 5
    if(puzzle.HasActiveSelection())throw std::runtime_error("D-pad must only focus a piece");
    press(a);
    if(!puzzle.HasActiveSelection())throw std::runtime_error("A did not pick up puzzle piece");
    press(lb);
    if(puzzle.CycleFocus(true))throw std::runtime_error("shoulder focus must be locked while holding");
    press(stick);
    const auto elements=puzzle.Elements();
    if(elements.size()!=7 || elements[4].property!=5 || elements[4].origin!=std::array{2,3})
        throw std::runtime_error("left stick did not slide focused puzzle piece 5");
    press(a);
    if(!puzzle.Visible() || puzzle.HasActiveSelection())throw std::runtime_error("A did not drop puzzle piece");
    for(unsigned i=0;i<5;++i)press(lb); // 5 -> 4 -> 3 -> 2 -> 1 -> 7
    press(a);press(right);press(a);
    if(puzzle.Elements().at(6).origin!=std::array{2,0})throw std::runtime_error("LB did not wrap to piece 7");
    press(rb);press(a);press(right);press(a); // 7 -> 1
    if(puzzle.Elements().at(0).origin!=std::array{1,0})throw std::runtime_error("RB did not wrap to piece 1");
    press(a);press(b);
    if(!puzzle.Visible() || puzzle.HasActiveSelection())throw std::runtime_error("B must drop before closing");
    press(b);
    if(puzzle.Visible())throw std::runtime_error("B did not close puzzle without a selection");
}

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
