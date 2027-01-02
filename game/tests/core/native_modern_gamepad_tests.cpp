#include "core/session/native_modern_gamepad.h"
#include "core/effects/play_enhancement_input.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <algorithm>
using namespace pal4;
using namespace pal4::modern;
namespace {
void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
struct DeviceState{Sample sample;unsigned polls{},closes{};};
struct Fake final:IModernGamepadDevice{
    DeviceState& state;explicit Fake(DeviceState& s):state(s){}
    Sample Poll()override{++state.polls;return state.sample;}
    void Close()noexcept override{++state.closes;}
    const char* Backend()const noexcept override{return "test";}
};
void Reducer(){
    PlayToggleKey toggle;
    Check(toggle.Update(true) && !toggle.Update(true),"F10 window and polled paths share one press edge");
    Check(!toggle.Update(false) && toggle.Update(true),"F10 rearms only after release");
    StoryMouseHold mouse;
    Check(!mouse.Update(true,true,100) && !mouse.Update(true,true,399) && mouse.Update(true,true,400),"mouse story fast-forward requires a 300ms hold");
    Check(!mouse.Update(false,true,450) && !mouse.Update(true,false,500),"menus, choices and release stop mouse fast-forward");
    Input input;Sample pad;pad.connected=true;Context scene{GamepadInputContext::gameplay};
    (void)input.Update(true,true,pad,scene,0);
    pad.buttons[0]=true;auto out=input.Update(true,true,pad,scene,1);
    Check(out.confirm_held && out.keys.size()==1 && out.keys[0].down,"A press reaches both UI and raw input");
    out=input.Update(false,true,pad,scene,2);
    Check(!out.confirm_held && out.keys.size()==1 && !out.keys[0].down,"OFF releases a held A once");
    Check(input.Update(false,true,pad,scene,3).keys.empty(),"OFF emits no extra releases or actions");
    Check(input.Update(true,true,pad,scene,4).keys.empty(),"re-enable while held does not press A");
    pad.buttons[0]=false;(void)input.Update(true,true,pad,scene,5);
    pad.left_y=32767;out=input.Update(true,true,pad,scene,6);
    Check(out.movement.magnitude==1 && out.keys.empty(),"analog movement is separate from keyboard");
    out=input.Update(true,false,pad,scene,7);Check(out.movement.magnitude==0 && out.camera.magnitude==0,"focus loss neutralizes movement and camera");
    pad={};pad.connected=true;(void)input.Update(true,true,pad,scene,8);
    pad.dpad[0]=true;out=input.Update(true,true,pad,scene,9);
    Check(out.actions.size()==1 && out.actions[0]==GamepadAction::role_page,"scene D-pad selects F1 role page");
    Check(input.Update(true,true,pad,scene,100).actions.empty(),"navigation does not repeat every frame");
    Context menu{GamepadInputContext::menu};out=input.Update(true,true,pad,menu,101);
    Check(out.actions.empty() && out.keys.size()==2 && out.keys[0].key==38,"same D-pad becomes normal navigation in UI");
    {
        Input status;Sample sample;sample.connected=true;
        Context challenge=menu;challenge.challenge=StatusChallenge::click;
        unsigned now{};
        const auto tick=[&](bool held,bool focused=true){
            sample.buttons[0]=held;
            const auto state=status.Update(true,focused,sample,challenge,now+=500);
            Check(state.keys.empty() && state.actions.empty() && !state.confirm_held &&
                  !state.movement.magnitude && !state.camera.magnitude && state.story_speed==1.f,
                  "challenge must not send keyboard, scene, menu or camera input");
            return state.challenge_confirm;
        };
        (void)tick(false);
        sample.buttons[1]=sample.buttons[5]=sample.buttons[9]=sample.dpad[0]=true;
        sample.left_x=sample.right_y=32767;
        for(int n=0;n<36;++n)
            Check(!tick(true) && !tick(true) && tick(false) && !tick(false),"Click advances once per release");
        (void)tick(true);++challenge.challenge_generation;
        Check(!tick(false),"old release cannot advance a reopened Click challenge");
        (void)tick(true);
        Check(!tick(true,false) && !tick(true) && !tick(false),"focus loss and resume do not advance Click");
        (void)tick(true);sample.connected=false;
        Check(!tick(false),"disconnect does not advance Click");
        sample.connected=true;(void)tick(false);
        challenge.challenge=StatusChallenge::repeat;
        Check(tick(true) && !tick(true) && !tick(false),"Repeat stops once on press");
        Check(tick(true),"Repeat re-arms on release");
        sample.left_x=sample.right_y=0;challenge=scene;
        Check(!tick(true) && !tick(false),"held Repeat confirm cannot interact with Scene");
    }
    {
        Input board;Context puzzle=menu;puzzle.puzzle_board=true;
        Sample sample;sample.connected=true;
        (void)board.Update(true,true,sample,puzzle,0);
        sample.dpad[1]=sample.dpad[3]=true;sample.left_x=32767;
        auto step=board.Update(true,true,sample,puzzle,1);
        Check(step.keys.size()==2 && step.keys[0].key==40,"puzzle diagonal produces one arrow tap");
        sample.dpad={};
        Check(board.Update(true,true,sample,puzzle,500).keys.empty(),"puzzle waits for D-pad and stick neutral");
        sample.left_x=0;(void)board.Update(true,true,sample,puzzle,501);
        sample.left_x=32767;
        Check(board.Update(true,true,sample,puzzle,502).keys.size()==2,"puzzle re-arms on neutral");
        sample.left_x=0;sample.buttons[4]=true;
        Check(board.Update(true,true,sample,puzzle,503).actions==std::vector{GamepadAction::main_page_previous},
              "puzzle receives left shoulder edge");
        Check(board.Update(true,true,sample,puzzle,950).actions.empty(),"puzzle shoulder never repeats");
        sample.left_x=32767;
        (void)board.Update(true,true,sample,menu,951);
        Check(board.Update(true,true,sample,menu,1300).keys.size()==2,"ordinary menu direction repeat preserved");
    }
    pad={};pad.connected=true;Context combat{GamepadInputContext::gameplay,true,true};(void)input.Update(true,true,pad,combat,102);
    pad.buttons[6]=true;pad.buttons[2]=true;out=input.Update(true,true,pad,combat,103);
    Check(out.substitution==0 && out.actions.empty(),"LT+X substitutes without attacking");
    pad.buttons[6]=false;out=input.Update(true,true,pad,combat,104);Check(out.actions.empty(),"LT release keeps X consumed until face release");
    pad.buttons[2]=false;(void)input.Update(true,true,pad,combat,105);
    pad.buttons[2]=true;out=input.Update(true,true,pad,combat,106);
    Check(out.actions.size()==1 && out.actions[0]==GamepadAction::combat_attack,"fresh X attacks on wheel");
    pad.buttons[2]=false;pad.left_y=32767;out=input.Update(true,true,pad,combat,107);
    Check(out.keys.size()==6 && out.movement.magnitude==0 && out.camera.magnitude==0,"combat stick navigates wheel, never moves player or camera");
    pad.left_y=0;out=input.Update(true,true,pad,combat,108);Check(out.center_combat_attack && out.keys.empty(),"wheel center requests actual Attack hover without navigating through disabled outer buttons");
    pad.buttons[0]=true;(void)input.Update(true,true,pad,combat,109);pad.connected=false;
    Check(input.Update(true,true,pad,combat,110).keys.size()==1,"disconnect releases held confirm");
    input=Input{};pad={};pad.connected=true;
    Context story{GamepadInputContext::gameplay};story.narrative=true;story.dialogue=true;
    (void)input.Update(true,true,pad,story,200);
    pad.buttons[5]=true;out=input.Update(true,true,pad,story,201);
    Check(out.story_speed==5.f && out.actions.empty() && out.keys.size()==2,"held RB starts story at 5x with normal dialogue confirmation");
    Check(input.Update(true,true,pad,story,250).keys.empty(),"dialogue confirmation is rate limited");
    Check(input.Update(true,true,pad,story,350).keys.empty() &&
          input.Update(true,true,pad,story,401).keys.size()==2u,"5x dialogue confirmation waits 200ms instead of using the 10x cadence");
    Check(input.Update(true,true,pad,story,1201).story_speed==6.f,"RB ramp uses one wall-clock second per speed step");
    Check(input.Update(true,true,pad,story,5201).story_speed==10.f &&
          input.Update(true,true,pad,story,30201).story_speed==10.f,"RB ramp caps at original 10x maximum");
    pad.buttons[5]=false;Check(input.Update(true,true,pad,story,260).story_speed==1.f,"RB release immediately restores 1x");
    pad.buttons[5]=true;story.narrative=false;story.dialogue=false;
    Check(input.Update(true,true,pad,story,270).story_speed==1.f,"RB never accelerates free movement");
    story.input=GamepadInputContext::system_menu;story.narrative=true;
    Check(input.Update(true,true,pad,story,280).story_speed==1.f,"RB never accelerates menus or choices");
    StorySpeedRamp ramp;
    Check(ramp.Update(true,0xfffffff0u)==5.f && ramp.Update(true,984u)==6.f,"speed ramp handles Windows timer rollover");
    Check(ramp.Update(false,985u)==1.f && ramp.Update(true,986u)==5.f,"release restarts the next hold at 5x");
    input=Input{};pad={};pad.connected=true;pad.left_y=30000;pad.buttons[0]=true;
    out=input.Update(true,true,pad,menu,300);
    Check(out.keys.size()==2 && out.keys[0].key==38 && !out.confirm_held,
        "reconnection immediately accepts stick navigation while only held confirm is suppressed");
    (void)input.Update(true,false,pad,menu,301);
    out=input.Update(true,true,pad,menu,302);
    Check(out.keys.size()==2 && out.keys[0].key==38 && !out.confirm_held,
        "focus return never requires a neutral stick before UI directions respond");
    input=Input{};pad={};pad.connected=true;pad.left_x=10000;pad.right_x=18000;pad.right_y=12000;
    const auto normal=input.Update(true,true,pad,scene,400,{15000,8000,false,false});
    const auto inverted=input.Update(true,true,pad,scene,401,{0,8000,true,true});
    Check(normal.movement.magnitude==0&&inverted.movement.magnitude>0,"configured left deadzone reaches real movement consumer");
    Check(normal.camera.x>0&&normal.camera.y>0&&inverted.camera.x==-normal.camera.x&&inverted.camera.y==-normal.camera.y,"camera inversion preserves real stick magnitude and reverses axes");
}
void Lifetime(const std::filesystem::path& root){
    DeviceState state;state.sample.connected=true;
    {NativeModernGamepad locked(root/"locked",false,std::make_unique<Fake>(state));
        Check(locked.Locked() && !locked.Enabled() && !locked.Toggle(),"comparison lock cannot be toggled");
        for(unsigned i=0;i<100;++i)(void)locked.Tick(true,{},i);
        Check(state.polls==0 && !std::filesystem::exists(root/"locked"),"comparison never polls, loads settings or writes status");}
    state={};state.sample.connected=true;
    {NativeModernGamepad runtime(root/"play",true,std::make_unique<Fake>(state));
        (void)runtime.Tick(true,{},0);Check(state.polls==1,"enabled foreground polls device");
        (void)runtime.Tick(false,{},1);Check(state.polls==1,"background never polls physical device");
        runtime.SetAnalogSettings({4000,5000,true,true});
        (void)runtime.Toggle();const auto closes=state.closes;
        for(unsigned i=0;i<100;++i)(void)runtime.Tick(true,{},i);
        Check(state.polls==1 && closes>0,"toggle off closes device and bypasses all polling");}
    {NativeModernGamepad reopened(root/"play",true,std::make_unique<Fake>(state));Check(!reopened.Enabled(),"OFF persists across restart");const auto analog=reopened.AnalogSettings();Check(analog.left_deadzone==4000&&analog.right_deadzone==5000&&analog.invert_camera_x&&analog.invert_camera_y,"controller preferences persist independently of enabled state");}
}
template<class T>T Proc(HMODULE dll,const char* name){auto p=reinterpret_cast<T>(GetProcAddress(dll,name));Check(p!=nullptr,name);return p;}
void SdlVirtual(){
    const auto dll=LoadLibraryW(L"SDL2.dll");Check(dll!=nullptr,"SDL2 test runtime required");
    auto init=Proc<decltype(&SDL_InitSubSystem)>(dll,"SDL_InitSubSystem");
    auto quit=Proc<decltype(&SDL_QuitSubSystem)>(dll,"SDL_QuitSubSystem");
    Check(init(SDL_INIT_GAMECONTROLLER)==0,"SDL2 public controller subsystem starts");
    const int physical=Proc<decltype(&SDL_NumJoysticks)>(dll,"SDL_NumJoysticks")();
    const int index=Proc<decltype(&SDL_JoystickAttachVirtual)>(dll,"SDL_JoystickAttachVirtual")(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,15,0);
    Check(index>=0,"SDL2 virtual gamepad attaches");
    auto* joystick=Proc<decltype(&SDL_JoystickOpen)>(dll,"SDL_JoystickOpen")(index);Check(joystick!=nullptr,"virtual device opens");
    Check(Proc<decltype(&SDL_JoystickSetVirtualAxis)>(dll,"SDL_JoystickSetVirtualAxis")(joystick,1,-24000)==0,"virtual left stick writes through SDL");
    Check(Proc<decltype(&SDL_JoystickSetVirtualButton)>(dll,"SDL_JoystickSetVirtualButton")(joystick,0,1)==0,"virtual A writes through SDL");
    auto device=CreateModernGamepadDevice();auto sample=device->Poll();
    Check(sample.connected && std::string_view(device->Backend())=="SDL2","real adapter selects SDL2 before XInput");
    const auto hint=Proc<decltype(&SDL_GetHint)>(dll,"SDL_GetHint")(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
    Check(hint && std::string_view(hint)=="1","SDL device sampling does not depend on an SDL-owned focus window");
    if(physical==0)Check(sample.left_y==24000 && sample.buttons[0],"SDL2 axis sign and A mapping match canonical input");
    device->Close();
    Proc<decltype(&SDL_JoystickClose)>(dll,"SDL_JoystickClose")(joystick);
    Check(Proc<decltype(&SDL_JoystickDetachVirtual)>(dll,"SDL_JoystickDetachVirtual")(index)==0,"only our virtual device detaches");
    quit(SDL_INIT_GAMECONTROLLER);FreeLibrary(dll);
    std::cout<<"SDL2 virtual controller tested; existing physical devices="<<physical<<'\n';
}
}
int main(int argc,char** argv){try{
    if(argc!=2)return 2;
    const auto root=std::filesystem::path(argv[1])/std::to_string(GetCurrentProcessId());
    Reducer();Lifetime(root);SdlVirtual();
    std::cout<<"modern gamepad switching, isolation, focus, disconnect, UI, combat and SDL2 contracts passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
