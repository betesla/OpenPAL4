#include "combat_host_services.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include "core/combat/cold_owner.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_skill_system_owner.h"
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
using namespace pal4::sdl_game;
namespace {
void Check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
struct MatFx final : ICombatMatFxSessionServices {
    void PrepareScripts() override {throw std::logic_error("unexpected MatFX boot");}
    void ExecuteScript(std::string_view) override {throw std::logic_error("unexpected MatFX script");}
    void CleanupScripts() override {}
    std::uint32_t SetupCombatCamera(std::uint32_t) override {throw std::logic_error("unexpected MatFX camera");}
    void WriteWord(std::uint32_t,std::uint32_t) override {throw std::logic_error("unexpected MatFX write");}
    bool EffectReady() const noexcept override{return false;}
    void ResetEffect() override {}
};
struct Activity final : IAnimationEventQueueActivityRuntime {
    ObjectMemory& memory;unsigned advanced{},deleted{},dispatched{};float delta{};std::uint32_t event_actor{},event_argument{};
    explicit Activity(ObjectMemory& owner):memory(owner){}
    void DeleteAnimation(std::uint32_t id) override{++deleted;(void)memory.Free(id);}
    void AdvanceAnimation(std::uint32_t,float value) override{++advanced;delta=value;}
    void CallAnimationEvent(std::uint32_t actor,std::uint32_t argument) override{++dispatched;event_actor=actor;event_argument=argument;}
    std::uint32_t AnimationFinished(std::uint32_t) override{return 0;}
};
}
int main(int argc,char** argv) try {
    if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
    const std::filesystem::path gamedata(argv[1]);
    ChapterCombatSystemOwner system;
    const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(gamedata));
    RandomNumberGenerator random;
    CombatSkillSystemOwner skill(data,random,std::filesystem::temp_directory_path());
    NativeScriptEventRouter router;MatFx matfx;GameCameraSystem cameras;CombatCameraProvider camera(cameras);
    ChapterCombatColdOwner cold(system,skill,router,matfx,gamedata,
        [](std::uint32_t,std::uint32_t,std::uint32_t){});
    Activity activity(system.Memory());
    {
        ChapterCombatConsoleQueue queue(system,cold,activity);
        Check(queue.ReadyForActivityRebind(),"new console queue must permit activity binding");
        ChapterCombatStartConsoleServices console(system,cold,queue,camera,router);
        const auto animation=system.Memory().Allocate(56);
        system.Memory().WriteDword(animation+48u,0);system.Memory().WriteDword(animation+52u,0);
        queue.Add(animation,true,false);
        Check(!queue.ReadyForActivityRebind(),"live console animation must prevent activity rebinding");
        queue.Update(.25f);
        Check(activity.advanced==1 && activity.delta==.25f,"console queue did not update its actual activity");
        (void)queue.Dispatch(0x1234u);
        Check(activity.dispatched==1u && activity.event_actor==animation && activity.event_argument==0x1234u,
              "console queue did not dispatch to its actual activity");
        bool reset_seen{};
        const auto subscription=router.Subscribe(router.Key("combat_reset"),1,[&](std::uint32_t token){
            Check(system.Memory().ReadDword(token)==0,"Combat reset payload differs");reset_seen=true;
        });
        CombatSystemStart::ResetConsoleServices(system.Token(),console);
        Check(activity.deleted==1 && reset_seen,"Combat reset did not clear its owned queue or dispatch");
        Check(queue.ReadyForActivityRebind(),"drained console queue must permit activity rebinding");
        Check(cold.ConsoleSubscriptionCount()==23u,"Combat reset did not rebind console events");
        Check(router.Unsubscribe(subscription),"Combat reset observer did not retire");
    }
    Check(cold.ConsoleSubscriptionCount()==23u,"queue destruction changed console event ownership");
    std::cout<<"Combat console queue and Start reset passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
