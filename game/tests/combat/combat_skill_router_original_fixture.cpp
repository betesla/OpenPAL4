#include "core/combat/combat_skill_system_owner.h"
#include <functional>
#include <stdexcept>

namespace pal4::portable {
// Called while the real CombatSkillExecution remains bound to this owner.
void TestConcurrentSkillRouter(CombatSkillSystemOwner& system) {
    struct Probe final:ICombatSkillExecutionCallbacks {
        unsigned actor{},target{},callbacks{};
        std::function<void()> hook;
        void ActorEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {++actor;}
        void TargetEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {++target;}
        void InvokeCallback(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override {++callbacks;if(hook)hook();}
    } probe;
    constexpr std::uint32_t token=0x7fffa123u;
    system.BindExecution(probe);
    struct Unbind final {CombatSkillSystemOwner& system;Probe& probe;std::uint32_t token{};
        ~Unbind(){if(token)system.UnregisterExecutionToken(probe,token);system.UnbindExecution(probe);}
    } unbind{system,probe};
    system.RegisterExecutionToken(probe,token);unbind.token=token;
    const auto skill=system.FindSkill(17057);
    if(!skill)throw std::logic_error("original router fixture Skill17057 missing");
    system.ProcessSkillRecord(skill,token,token,token);
    if(!probe.callbacks || probe.actor!=2u*probe.callbacks || probe.target!=2u*probe.callbacks)
        throw std::logic_error("second provider did not use the shared SkillSystem chain");
    Probe inner;constexpr std::uint32_t inner_token=0x7fffa124u;
    system.BindExecution(inner);Unbind inner_unbind{system,inner};
    system.RegisterExecutionToken(inner,inner_token);inner_unbind.token=inner_token;
    bool invoked{},rejected{};
    inner.hook=[&] {
        if(invoked)return;
        invoked=true;
        system.UnregisterExecutionToken(probe,token);unbind.token=0;
        try {system.UnbindExecution(probe);}
        catch(const std::logic_error&) {rejected=true;}
        system.RegisterExecutionToken(probe,token);unbind.token=token;
    };
    bool entered{};
    probe.hook=[&] {if(entered)return;entered=true;system.ProcessSkillRecord(skill,inner_token,inner_token,inner_token);};
    system.ProcessSkillRecord(skill,token,token,token);
    if(!invoked || !rejected)throw std::logic_error("nested skill execution unbound its active outer provider");
}
}
