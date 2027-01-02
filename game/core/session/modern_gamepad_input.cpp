#include "core/session/modern_gamepad_input.h"
#include <algorithm>
namespace pal4::modern {
namespace {
constexpr std::array<unsigned,4> arrows{38,40,37,39};
void Tap(Output& out,unsigned key){out.keys.push_back({key,true});out.keys.push_back({key,false});}
}
Output Input::Update(bool enabled,bool focused,const Sample& s,Context ctx,std::uint32_t now,AnalogOptions options){
    Output out;
    if(!enabled || !focused || !s.connected){
        if(confirm_)out.keys.push_back({32,false});
        *this=Input{};return out;
    }
    if(!live_){live_=true;suppressed_buttons_=s.buttons;}
    const bool challenge_changed=ctx.challenge!=context_.challenge ||
        ctx.challenge_generation!=context_.challenge_generation;
    if(challenge_changed){
        click_armed_=false;
        // A held through a timeout, re-open or pointer stop belongs to the old page.
        for(std::size_t i=0;i<s.buttons.size();++i)
            if(previous_.buttons[i])suppressed_buttons_[i]=true;
        for(std::size_t i=0;i<s.dpad.size();++i)
            if(previous_.dpad[i])suppressed_dpad_[i]=true;
    }
    auto current=s;
    for(std::size_t i=0;i<current.dpad.size();++i){
        if(!current.dpad[i])suppressed_dpad_[i]=false;
        current.dpad[i]=current.dpad[i] && !suppressed_dpad_[i];
    }
    for(std::size_t i=0;i<current.buttons.size();++i){
        if(!current.buttons[i])suppressed_buttons_[i]=false;
        current.buttons[i]=current.buttons[i] && !suppressed_buttons_[i];
    }
    const bool entering_wheel=ctx.wheel && !context_.wheel;
    if(challenge_changed || ctx.input!=context_.input || ctx.combat!=context_.combat || ctx.wheel!=context_.wheel || ctx.puzzle_board!=context_.puzzle_board){
        directions_={};buttons_={};sector_=GamepadCombatWheelSector::none;
        puzzle_direction_held_=false;
    }
    context_=ctx;
    const auto mapping=DefaultXbox360GamepadMapping();
    if(ctx.challenge!=StatusChallenge::none){
        // Status windows run inside Scene, but own the entire pad. Never turn
        // a synthetic key-up on disconnect or focus loss into Click progress.
        if(confirm_)out.keys.push_back({32,false});
        confirm_=false;
        const bool held=IsMappedGamepadActionPressed(mapping,GamepadAction::confirm,current.buttons);
        const bool pressed=held && !IsMappedGamepadActionPressed(mapping,GamepadAction::confirm,previous_.buttons);
        if(ctx.challenge==StatusChallenge::click){
            out.challenge_confirm=click_armed_ && !held;
            click_armed_=held;
        }else out.challenge_confirm=pressed;
        story_repeat_={};story_speed_.Update(false,now);
        previous_=current;
        return out;
    }
    const auto filtered=BuildGamepadCombatSubstitutionPlan(ctx.combat,current.buttons,previous_.buttons,substitution_);
    out.substitution=filtered.slot;
    const bool space=IsMappedGamepadActionPressed(mapping,GamepadAction::confirm,filtered.buttons);
    if(space!=confirm_){out.keys.push_back({32,space});confirm_=space;}
    out.confirm_held=space;
    const bool fast=ctx.narrative && !ctx.combat && ctx.input==GamepadInputContext::gameplay &&
        current.buttons[static_cast<unsigned>(Xbox360Button::right_shoulder)];
    out.story_speed=story_speed_.Update(fast,now);
    const auto story_interval=1000u/static_cast<unsigned>(out.story_speed);
    if(ConsumeGamepadRepeat(fast && ctx.dialogue && !space,now,story_interval,story_interval,&story_repeat_))Tap(out,32);
    for(std::size_t i=0;i<kXbox360ButtonCount;++i){
        const auto button=static_cast<Xbox360Button>(i);
        if(fast && button==Xbox360Button::right_shoulder)continue;
        const auto action=ResolveGamepadActionForContext(button,mapping.bindings[i],ctx.input,ctx.combat,ctx.wheel);
        if(action==GamepadAction::confirm || action==GamepadAction::none)continue;
        const bool page=action==GamepadAction::main_page_previous || action==GamepadAction::main_page_next ||
                        action==GamepadAction::sub_page_previous || action==GamepadAction::sub_page_next;
        const bool dispatch=page && !ctx.puzzle_board?ConsumeGamepadRepeat(filtered.buttons[i] && (ctx.input==GamepadInputContext::system_menu || ctx.trade),now,300,110,&buttons_[i]):
            filtered.buttons[i] && !previous_.buttons[i];
        if(dispatch)out.actions.push_back(action);
    }
    const auto stick=BuildGamepadAnalogStick(s.left_x,s.left_y,std::clamp(options.left_deadzone,0,30000));
    if(ctx.input==GamepadInputContext::gameplay && !ctx.combat){
        out.movement=stick;out.camera=BuildGamepadAnalogStick(s.right_x,s.right_y,std::clamp(options.right_deadzone,0,30000));
        if(options.invert_camera_x)out.camera.x=-out.camera.x;
        if(options.invert_camera_y)out.camera.y=-out.camera.y;
    }
    const bool shortcuts=ctx.input==GamepadInputContext::gameplay && !ctx.combat;
    auto navigation=current.dpad;
    if(ctx.wheel){
        const auto sector=SelectGamepadCombatWheelSector(stick,sector_);
        if(entering_wheel && sector==GamepadCombatWheelSector::none)out.center_combat_attack=true;
        if(sector!=sector_){
            if(sector==GamepadCombatWheelSector::none)out.center_combat_attack=true;
            else {
            const auto plan=BuildGamepadCombatWheelNavigationPlan(sector);
            for(std::size_t i=0;i<plan.count;++i)Tap(out,arrows[static_cast<unsigned>(plan.directions[i])]);
            }
            sector_=sector;
        }
    }else if(!shortcuts){
        const auto axes=BuildGamepadUiNavigationAxes(stick);
        navigation[0]|=axes.up;navigation[1]|=axes.down;navigation[2]|=axes.left;navigation[3]|=axes.right;
    }
    if(ctx.puzzle_board){
        // A held direction, including a diagonal or overlapping stick and D-pad,
        // must not silently spend extra moves. Rearm only on neutral.
        const auto first=std::find(navigation.begin(),navigation.end(),true);
        const bool held=first!=navigation.end();
        if(held && !puzzle_direction_held_)Tap(out,arrows[first-navigation.begin()]);
        puzzle_direction_held_=held;
    }else for(std::size_t i=0;i<4;++i){
        if(ConsumeGamepadRepeat(navigation[i],now,300,110,&directions_[i])){
            if(shortcuts)out.actions.push_back(SelectGameplayDpadAction(static_cast<GamepadDpadDirection>(i)));
            else Tap(out,arrows[i]);
        }
    }
    previous_=current;return out;
}
} // namespace pal4::modern
