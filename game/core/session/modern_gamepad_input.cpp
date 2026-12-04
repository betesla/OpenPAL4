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
    auto current=s;
    for(std::size_t i=0;i<current.buttons.size();++i){
        if(!current.buttons[i])suppressed_buttons_[i]=false;
        current.buttons[i]=current.buttons[i] && !suppressed_buttons_[i];
    }
    const bool entering_wheel=ctx.wheel && !context_.wheel;
    if(ctx.input!=context_.input || ctx.combat!=context_.combat || ctx.wheel!=context_.wheel){
        directions_={};buttons_={};sector_=GamepadCombatWheelSector::none;
    }
    context_=ctx;
    const auto filtered=BuildGamepadCombatSubstitutionPlan(ctx.combat,current.buttons,previous_.buttons,substitution_);
    out.substitution=filtered.slot;
    const auto mapping=DefaultXbox360GamepadMapping();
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
        const bool dispatch=page?ConsumeGamepadRepeat(filtered.buttons[i] && (ctx.input==GamepadInputContext::system_menu || ctx.trade),now,300,110,&buttons_[i]):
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
    auto navigation=s.dpad;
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
    for(std::size_t i=0;i<4;++i){
        if(ConsumeGamepadRepeat(navigation[i],now,300,110,&directions_[i])){
            if(shortcuts)out.actions.push_back(SelectGameplayDpadAction(static_cast<GamepadDpadDirection>(i)));
            else Tap(out,arrows[i]);
        }
    }
    previous_=current;return out;
}
} // namespace pal4::modern
