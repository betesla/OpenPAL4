#include "../../app/combat/combat_render_callback_slot.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/objects/game_camera.h"
#include <SDL.h>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
using namespace pal4::sdl_game;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
class TestPointer final : public ICombatPointerCommandDispatchHook {
public:
    bool Available() const noexcept override { return true; }
    bool Installed() const noexcept override { return bool(callback); }
    void Install(Callback value) override { if(callback || !value)throw std::logic_error("invalid hook install");callback=std::move(value); }
    void Uninstall() override { callback={}; }
    Callback callback;
};
void TestPortableSlot(){
    const auto center=CombatPointerGeometry::MapPointerToCanvas(800,450,1600,900);
    Check(center && (*center)[0]==0.5f && (*center)[1]==0.5f,"portable pointer viewport mapping failed");
    Check(!CombatPointerGeometry::MapPointerToCanvas(1,450,1600,900),"portable pointer accepted letterbox");
    ChapterCombatSystemOwner system;TestPointer pointer;CombatCallbackSlot slot(system,pointer);
    const auto scene=slot.RegisterScene([](const CombatPointerRayInput&){return 71u;});
    Check(pointer.Installed() && pointer.callback({})==71u,"portable scene hook was not bound");
    CombatSystemStartRender::Install(system.Token(),slot);
    slot.Install([](const CombatPointerRayInput&){return 42u;});
    Check(pointer.callback({})==42u,"portable combat hook was not bound");
    bool rejected{};try{slot.UnregisterScene(scene);}catch(const std::logic_error&){rejected=true;}
    Check(rejected,"portable scene callback retired while borrowed");
    slot.Uninstall();slot.SetRenderCallback(system.ReadWord(system.Token()+428u));
    Check(pointer.callback({})==71u,"portable scene callback was not restored");
    slot.UnregisterScene(scene);Check(!pointer.Installed(),"portable hook remained installed");
}
void Test(SDL_Window* window){
    ChapterCombatSystemOwner system;SdlCombatRenderCallbackSlot slot(system,window);
    CombatPointerRayInput ray{};Check(slot.DispatchRay(ray)==2u,"empty SDL callback slot did not use original null result");
    unsigned scene_calls{},combat_calls{};
    const auto scene=slot.RegisterScene([&](const CombatPointerRayInput&){++scene_calls;return 71u;});
    Check(slot.DispatchRay(ray)==71u && scene_calls==1u,"actual Scene callback was not consumed");
    CombatSystemStartRender::Install(system.Token(),slot);
    Check(system.ReadWord(system.Token()+428u)==scene && slot.GetRenderCallback()==CombatSystemStartRender::kRenderCallback,
          "Combat did not save the live Scene callback");
    slot.Install([&](const CombatPointerRayInput& input){
        ++combat_calls;Check(input.normalized_screen[0]>=0 && input.normalized_screen[0]<1,"SDL pointer was not normalized");
        bool blocked{};try{slot.SetRenderCallback(scene);}catch(const std::invalid_argument&){blocked=true;}
        Check(blocked,"SDL callback changed during dispatch");return 42u;
    });
    bool borrowed{};try{slot.UnregisterScene(scene);}catch(const std::logic_error&){borrowed=true;}
    Check(borrowed,"Scene callback retired while Combat still saved it");
    SDL_Event event{};event.type=SDL_MOUSEMOTION;event.motion.windowID=SDL_GetWindowID(window);event.motion.x=400;event.motion.y=300;
    slot.ObserveEvent(event);GameCameraSystem cameras;CombatCameraProvider camera(cameras);
    Check(camera.Setup()==CombatCameraProvider::kCameraToken,"Combat camera setup failed");
    {auto active=camera.Activate();const auto result=slot.DispatchPending(camera);
        Check(result && *result==42u && combat_calls==1u && scene_calls==1u,"actual SDL event did not reach the installed Combat slot");}
    slot.Uninstall();slot.SetRenderCallback(system.ReadWord(system.Token()+428u));
    Check(slot.DispatchRay(ray)==71u && scene_calls==2u,"Scene callback was not restored after Combat");
    slot.UnregisterScene(scene);Check(slot.DispatchRay(ray)==2u,"retired Scene callback remained installed");
    CombatSystemStartRender::Install(system.Token(),slot);
    Check(system.ReadWord(system.Token()+428u)==0u,"empty Scene callback was not saved as empty");
    slot.Install([&](const CombatPointerRayInput&){++combat_calls;return 42u;});
    Check(slot.DispatchRay(ray)==42u && combat_calls==2u,"Combat callback did not dispatch from an empty Scene slot");
    slot.Uninstall();slot.SetRenderCallback(system.ReadWord(system.Token()+428u));
    Check(slot.DispatchRay(ray)==2u,"empty Scene callback was not restored");
}
}
int main(){
    try{TestPortableSlot();}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    if(SDL_Init(SDL_INIT_VIDEO)!=0){std::cerr<<SDL_GetError()<<'\n';return 1;}
    int result{};
    try{
        std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("Combat callback contract",0,0,800,600,SDL_WINDOW_HIDDEN),&SDL_DestroyWindow);
        if(!window)throw std::runtime_error(SDL_GetError());
        Test(window.get());
        std::cout<<"SDL actual callback slot install, dispatch and restore passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';result=1;}
    SDL_Quit();return result;
}
