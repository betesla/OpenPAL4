#include "../scene_skill_touch.h"
#define SDL_MAIN_HANDLED
#include "../../../app/sdl/touch_controls.h"
#include <cassert>

using namespace pal4::sdl_game;

SDL_Event Touch(const TouchControls& controls,Uint32 type,int id,TouchControlPoint position){
    SDL_Event event{};
    event.type=type;
    event.tfinger.touchId=1;
    event.tfinger.fingerId=id;
    event.tfinger.x=position.x/controls.Layout().width;
    event.tfinger.y=position.y/controls.Layout().height;
    return event;
}
int main(){
    TouchControls c;
    c.Configure(1920,1080,TouchControlMode::field);
    assert(c.Visual().visible && !c.Visual().combat && !c.Visual().fieldJumpVisible);
    const auto a=c.Layout().buttonCenters[0],y=c.Layout().buttonCenters[3];
    SDL_Event p{};
    assert(c.Handle(Touch(c,SDL_FINGERDOWN,1,a)));
    assert(c.TakePress(TouchButton::a) && c.Held(TouchButton::a));
    assert(!c.TakePress(TouchButton::y) && !c.PopPointer(p));
    assert(c.Handle(Touch(c,SDL_FINGERUP,1,a)) && !c.Held(TouchButton::a));
    // No hidden Jump action outside a native jump context.
    c.Handle(Touch(c,SDL_FINGERDOWN,2,y));
    c.Handle(Touch(c,SDL_FINGERUP,2,y));
    assert(!c.TakePress(TouchButton::y));
    while(c.PopPointer(p)){}
    c.Configure(1920,1080,TouchControlMode::field,true);
    assert(c.Visual().fieldJumpVisible);
    c.Handle(Touch(c,SDL_FINGERDOWN,3,y));
    assert(c.TakePress(TouchButton::y) && c.Held(TouchButton::y));
    c.Configure(1920,1080,TouchControlMode::field);
    assert(c.Visual().fieldJumpVisible && c.Held(TouchButton::y));
    c.Handle(Touch(c,SDL_FINGERUP,3,y));
    assert(!c.Visual().fieldJumpVisible && !c.Held(TouchButton::y));
    // HUD hit ownership bypasses camera/virtual buttons and feeds one pointer.
    c.Handle(Touch(c,SDL_FINGERDOWN,4,a),true);
    assert(c.PopPointer(p) && p.type==SDL_MOUSEBUTTONDOWN && p.button.which==SDL_TOUCH_MOUSEID);
    assert(!c.TakePress(TouchButton::a));
    c.Handle(Touch(c,SDL_FINGERUP,4,a));
    assert(c.PopPointer(p) && p.type==SDL_MOUSEBUTTONUP && !c.PopPointer(p));
    c.Configure(1920,1080,TouchControlMode::combat,true);
    assert(c.Visual().combat && !c.Visual().fieldJumpVisible);
    const auto b=c.Layout().buttonCenters[1];
    c.Handle(Touch(c,SDL_FINGERDOWN,5,b),true);
    assert(c.TakePress(TouchButton::b) && !c.PopPointer(p));
    c.Configure(1920,1080,TouchControlMode::pointer);
    assert(!c.Visual().visible && !c.Held(TouchButton::b));
    c.Handle(Touch(c,SDL_FINGERDOWN,6,b));
    assert(c.PopPointer(p) && p.type==SDL_MOUSEBUTTONDOWN);
    c.Cancel();
    assert(c.PopPointer(p) && p.type==SDL_MOUSEMOTION && p.motion.x==-1);
    assert(c.PopPointer(p) && p.type==SDL_MOUSEBUTTONUP && !c.PopPointer(p));

    using namespace pal4::android;
    const std::array<HudTouchRect,2> skills{{{10,10,20,20},{38,10,20,20}}};
    const std::array<HudTouchRect,2> reserved{{{63,8,25,24},{10,35,48,20}}};
    assert(PickSceneSkillTouch(skills,reserved,12,18)==0);
    assert(PickSceneSkillTouch(skills,reserved,40,18)==1);
    assert(PickSceneSkillTouch(skills,reserved,6,18)==0);
    assert(PickSceneSkillTouch(skills,reserved,32,18)==0);
    assert(PickSceneSkillTouch(skills,reserved,36,18)==1);
    assert(!PickSceneSkillTouch(skills,reserved,34,18)); // exact tie
    assert(!PickSceneSkillTouch(skills,reserved,63,18)); // minimap button
    assert(!PickSceneSkillTouch(skills,reserved,20,35)); // map body
    assert(!PickSceneSkillTouch(skills,reserved,10,40)); // no generous click-through
}
