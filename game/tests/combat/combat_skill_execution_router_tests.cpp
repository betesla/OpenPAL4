#include "core/combat/combat_skill_execution_router.h"
#include "core/combat/combat_skill_system_owner.h"
#include <stdexcept>

using namespace pal4::portable;
namespace {
struct Provider final:ICombatSkillExecutionCallbacks {
    void ActorEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {}
    void TargetEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {}
    void InvokeCallback(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {}
};
template<class F> void Reject(F f) {try{f();}catch(const std::logic_error&){return;}throw std::runtime_error("router accepted invalid operation");}
}
int main() {
    CombatSkillExecutionRouter router;Provider combat,scene;
    Reject([&]{router.Register(combat,1);});
    router.Bind(combat);router.Bind(scene);
    Reject([&]{router.Bind(combat);});Reject([&]{router.Register(combat,0);});
    router.Register(combat,1);router.Register(combat,2);router.Register(scene,3);
    if(&router.Resolve(1,2,1)!=&combat || &router.Resolve(3,3,3)!=&scene)
        throw std::runtime_error("router selected wrong owner");
    if(&router.Resolve(0,2,0)!=&combat || &router.Resolve(0,0,0,&scene)!=&scene)
        throw std::runtime_error("router rejected an explicit null-context operation");
    Reject([&]{(void)router.Resolve(0,0,0);});
    Reject([&]{(void)router.Resolve(0,1,0,&scene);});
    Reject([&]{router.Register(scene,1);});
    Reject([&]{(void)router.Resolve(1,2,3);});
    Reject([&]{(void)router.Resolve(1,2,4);});
    Reject([&]{router.Unregister(scene,1);});
    Reject([&]{router.Unbind(combat);});
    router.Unregister(combat,1);router.Unregister(combat,2);router.Unregister(scene,3);
    Reject([&]{(void)router.Resolve(1,1,1);});
    router.Unbind(combat);router.Unbind(scene);
    if(!router.Empty())throw std::runtime_error("router retained owner");
}
