#include "app/sdl/mod_ui.h"
#include <stdexcept>

// This executable only consumes the SDL event ABI; it does not link the
// windowing library or open physical controllers. Supply one synthetic pad
// to exercise the same director chord lookup as the real SDL players.
#if defined(PAL4_MOD_HEADLESS_RUNTIME) && defined(PAL4_TEST_SDL_EVENTS)
struct _SDL_GameController { Sint16 trigger; Uint8 shoulder; };
static _SDL_GameController testPad{};
extern "C" {
SDL_GameController* SDLCALL SDL_GameControllerFromInstanceID(SDL_JoystickID id) {
    return id==42 ? &testPad : nullptr;
}
const char* SDLCALL SDL_GameControllerGetStringForButton(SDL_GameControllerButton key) {
    return key==SDL_CONTROLLER_BUTTON_X ? "x" : nullptr;
}
Sint16 SDLCALL SDL_GameControllerGetAxis(SDL_GameController* pad,SDL_GameControllerAxis key) {
    return key==SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? pad->trigger : 0;
}
Uint8 SDLCALL SDL_GameControllerGetButton(SDL_GameController* pad,SDL_GameControllerButton key) {
    return key==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER ? pad->shoulder : 0;
}
}
#endif

namespace {
using namespace pal4;
using namespace pal4::portable;
void expect(bool ok,const char* label) {
    if (!ok) throw std::runtime_error(label);
}

struct Batch final : DrawOverlayView {
    std::vector<std::string> labels;
    int rendered{};
    std::array<unsigned,2> ViewportSize()const noexcept override{return {2400,1080};}
    void Text(std::string_view,std::string_view s,const OverlayRectangle& box,const OverlayRectangle&,
              float,float scale) override {
        expect(box[0]>=0 && box[2]<=2400 && box[1]>=0 && box[3]<=1080 && scale==1.8f,"layout");
        labels.emplace_back(s);
    }
    void Image(std::string_view,std::string_view,const OverlayRectangle&,const OverlayRectangle&,float)override{}
    float FontLineSpacing(std::string_view)override{return 0;}
    float MeasureText(std::string_view,std::string_view,float)override{return 0;}
    std::array<float,2> ImageSize(std::string_view,std::string_view)override{return {};}
    std::size_t Pending()const noexcept override{return labels.size();}
    void Clear()noexcept override{labels.clear();}
    void Render() override{++rendered;}
    DrawOverlaySnapshot Snapshot()const override{return {};}
};
}

void test_sdl_inputs() {
    auto batch=std::make_shared<Batch>();
    int hits=0;
    sdl_game::ModUi ui(batch,[&](auto owner,auto method,int value){
        expect(mods::InvokeUiAction(owner,method,value)==11,"SDL action result");
        ++hits;
    });
    ui.Tick(true);
    ui.Draw();
    expect(batch->rendered==1 && batch->labels.size()==2 && batch->labels.back()=="> A","overlay");
    auto send=[&](const SDL_Event& event){return ui.EventAt(event,1200,540);};
    auto touch=[&](Uint32 type,int id,float x,float y){
        SDL_Event e{};e.type=type;e.tfinger.fingerId=id;e.tfinger.x=x;e.tfinger.y=y;return send(e);
    };
    auto key=[&](Uint32 type,SDL_Keycode sym,bool repeat=false){
        SDL_Event e{};e.type=type;e.key.keysym.sym=sym;e.key.repeat=repeat;return send(e);
    };
    auto pad=[&](Uint32 type,Uint8 button){
        SDL_Event e{};e.type=type;e.cbutton.button=button;return send(e);
    };
    expect(!key(SDL_KEYDOWN,SDLK_UP),"inactive focus leaked");
    expect(touch(SDL_FINGERDOWN,4,.23f,.08f) && !touch(SDL_FINGERUP,5,.23f,.08f) &&
           touch(SDL_FINGERUP,4,.23f,.08f) && hits==1,"touch capture");
    SDL_Event mouse{};mouse.type=SDL_MOUSEBUTTONDOWN;mouse.button.button=SDL_BUTTON_LEFT;
    mouse.button.x=276;mouse.button.y=42;expect(send(mouse),"mouse capture");
    mouse.type=SDL_MOUSEBUTTONUP;expect(send(mouse) && hits==2,"mouse scale");
    expect(key(SDL_KEYDOWN,SDLK_F6) && key(SDL_KEYDOWN,SDLK_F6,true) &&
           key(SDL_KEYUP,SDLK_F6) && hits==3,"key repeat");
    expect(pad(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_X) &&
           pad(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_X) && hits==4,"pad");
    expect(key(SDL_KEYDOWN,SDLK_RETURN),"confirm");
    ui.Tick(false);ui.Tick(true);
    expect(key(SDL_KEYUP,SDLK_RETURN) && hits==4,"context cancellation");
    expect(touch(SDL_FINGERDOWN,9,.75f,.04f) && touch(SDL_FINGERUP,9,.75f,.04f),"toggle");
    ui.Draw();
    expect(batch->labels.size()==1 && !key(SDL_KEYDOWN,SDLK_F6),"hidden panel");
    expect(pad(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_LEFTSTICK) &&
           pad(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_LEFTSTICK),"reopen");
    expect(key(SDL_KEYDOWN,SDLK_F6),"pre-focus loss");
    SDL_Event lost{};lost.type=SDL_WINDOWEVENT;lost.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    expect(!send(lost) && !key(SDL_KEYUP,SDLK_F6) && hits==4,"focus cancellation");
    struct Battle final : mods::BattlePort {
        std::vector<mods::BattleLabel> lines{{"battle",20,20,100,60,mods::BattleInput::Skill,true}};
        std::vector<mods::BattleInput> actions;
        bool active{true};
        bool advance(CombatSystemFrameState&,float) override{return active;}
        bool visible()const noexcept override{return active;}
        const std::vector<mods::BattleLabel>& labels()const noexcept override{return lines;}
        void input(mods::BattleInput action)noexcept override{actions.push_back(action);}
    } battle;
    mods::battlePort=&battle;
    ui.Tick(false);ui.Draw();
    expect(batch->labels==std::vector<std::string>{"battle"},"replacement HUD");
    expect(touch(SDL_FINGERDOWN,12,.23f,.08f) && touch(SDL_FINGERUP,12,.23f,.08f),"battle touch");
    expect(pad(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_DPAD_RIGHT) &&
           pad(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_DPAD_RIGHT),"battle pad");
    expect(key(SDL_KEYDOWN,SDLK_ESCAPE),"battle restore");
    battle.active=false;
    expect(key(SDL_KEYUP,SDLK_ESCAPE) && !key(SDL_KEYDOWN,SDLK_RETURN),"battle release capture");
    using K=mods::BattleInput;
    expect(battle.actions==std::vector<K>{K::Skill,K::Target,K::Cancel} && hits==4,"battle exclusive actions");
#if defined(PAL4_MOD_HEADLESS_RUNTIME) && defined(PAL4_TEST_SDL_EVENTS)
    sdl_game::DirectorShortcuts shortcuts;
    mods::BattleBindings bindings{{{"Pad.rt+x",K::Skill},{"Pad.rb+x",K::Swap},{"Pad.x",K::Target}}};
    SDL_Event shortcut{};
    shortcut.type=SDL_CONTROLLERBUTTONDOWN;
    shortcut.cbutton.which=42;
    shortcut.cbutton.button=SDL_CONTROLLER_BUTTON_X;
    battle.actions.clear();
    testPad={17000,1};
    expect(shortcuts.route(bindings,shortcut,battle),"director trigger");
    testPad.trigger=0;
    expect(shortcuts.route(bindings,shortcut,battle),"director shoulder");
    shortcut.cbutton.which=7;
    expect(shortcuts.route(bindings,shortcut,battle),"disconnected pad fallback");
    expect(battle.actions==std::vector<K>{K::Skill,K::Swap,K::Target},"chord precedence or device isolation");
    testPad={};
#endif
    mods::battlePort=nullptr;
    // Key-down actions share the panel handler but do not synthesize a
    // pointer. A repeat, generated text event or key-up must not double-apply.
    mods::ui::System controls;
    controls.Load({{"ui/panels/playback/sample",{"sample",R"({
      "format":1,"id":"demo","controls":[
      {"type":"button","id":"down","text":"-","action":"step","value":-5,"bindings":["press:["],"x":8,"y":100,"width":80,"height":48},
      {"type":"button","id":"up","text":"+","action":"step","value":5,"bindings":["press:]"],"x":96,"y":100,"width":80,"height":48}
      ]})"}}});
    sdl_game::PressKeys press;
    int number=100;
    mods::ui::Action adjust=[&](auto owner,auto method,int change){
        expect(owner=="sample" && method=="step","binding target");
        number+=change;
    };
    auto edge=[&](Uint32 type,SDL_Keycode code,bool repeat=false,bool available=true){
        SDL_Event e{};e.type=type;e.key.keysym.sym=code;e.key.repeat=repeat;
        return press.Route(e,controls,available,adjust);
    };
    expect(!edge(SDL_KEYDOWN,SDLK_LEFTBRACKET,false,false),"inactive context");
    expect(edge(SDL_KEYDOWN,SDLK_LEFTBRACKET) && number==95,"immediate press");
    expect(edge(SDL_KEYDOWN,SDLK_LEFTBRACKET,true) && number==95,"ignore auto repeat");
    SDL_Event character{};character.type=SDL_TEXTINPUT;character.text.text[0]='[';
    expect(press.Route(character,controls,true,adjust) && number==95,"consume text");
    character.text.text[1]='a';
    expect(!press.Route(character,controls,true,adjust),"do not swallow paste");
    expect(edge(SDL_KEYDOWN,SDLK_RIGHTBRACKET) && number==100,"simultaneous keys");
    expect(edge(SDL_KEYUP,SDLK_LEFTBRACKET,false,false) && number==100,"eat release on scene exit");
    press.Cancel();
    expect(!edge(SDL_KEYUP,SDLK_RIGHTBRACKET),"focus loss resets presses");
    controls.SetVisible(true);
    expect(controls.Pointer(100,110,true,false,adjust) && controls.Pointer(100,110,false,true,adjust)
           && number==105,"same touch action");
}
