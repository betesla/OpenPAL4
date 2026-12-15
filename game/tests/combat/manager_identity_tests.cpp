#include "core/combat/system_owner.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/scripting/native_script_event_router.h"

#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
static void Check(bool value) { if (!value) throw std::runtime_error("Combat manager identity check failed"); }
struct Context final : ICombatSchedulingContext {
    unsigned touches{};
    std::uint32_t TargetId() const override { return 0u; }
    void SetState(std::uint32_t) override {}
    std::uint32_t CombatState() const override { return 0u; }
    void TouchSkillSystem() override { ++touches; }
    void TouchGlobalSystem() override {}
};
int main() {
    try {
        ChapterCombatSystemOwner system;
        CombatActorRegistry registry;
        pal4::NativeScriptEventRouter router;
        Context context;
        const auto allocations=system.Memory().AllocationCount();
        {
            CombatSystemManagerEvents manager(registry,router,context,system);
            const auto id=manager.Address();
            Check(id && id!=system.Token() && system.ReadWord(system.Token()+396u)==id);
            Check(router.SubscriptionCount()==9u);
            manager.Pause();
            Check(manager.Paused() && system.Memory().ReadByte(id+124u)==1u);
            manager.Reset();
            Check(context.touches==3u && manager.Paused() && manager.Count()==0u);
            Check(system.ReadWord(system.Token()+396u)==id && router.SubscriptionCount()==9u);
            // A foreign payload probes the subscriptions without a staged actor.
            router.ClaimTypedPayloadOwner(&context);
            Check(router.DispatchTyped("ae_start_action",1u,&context)==1u);
            Check(router.DispatchTyped("ae_end_action",1u,&context)==1u);
            manager.Close();
            Check(!manager.Address() && system.ReadWord(system.Token()+396u)==0u && router.SubscriptionCount()==0u);
            Check(router.DispatchTyped("ae_start_action",1u,&context)==0u);
            Check(router.DispatchTyped("ae_end_action",1u,&context)==0u);
            router.ReleaseTypedPayloadOwner(&context);
        }
        {
            CombatSystemManagerEvents manager(registry,router,context,system);
            Check(system.ReadWord(system.Token()+396u)==manager.Address() && router.SubscriptionCount()==9u);
        }
        Check(system.ReadWord(system.Token()+396u)==0u && router.SubscriptionCount()==0u);
        Check(system.Memory().AllocationCount()==allocations);
        std::cout << "chapter Combat manager identity passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
