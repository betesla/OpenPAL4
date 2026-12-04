#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/native_combat_task_domain.h"
#include "core/base/random_number_generator.h"
#include <filesystem>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("Combat queue assertion");}
// Domain fixture exercises queue callbacks and ownership; it is not an attack.
struct Domain final:pal4::INativeCombatTaskDomain {
    struct Task{bool enabled{true},ready{},prepared{},waiting{};unsigned ticks{};std::uint32_t successor{};};
    std::map<std::uint32_t,Task> tasks;unsigned cancelled{},reset_disabled{};std::function<void(std::uint32_t)> on_update,on_prepare;
    bool Owns(std::uint32_t t)const noexcept override{return tasks.contains(t);}
    bool Ready(std::uint32_t t)const override{return tasks.at(t).ready;}
    bool Enabled(std::uint32_t t)const override{return tasks.at(t).enabled;}
    void SetEnabled(std::uint32_t t,bool v)override{tasks.at(t).enabled=v;}
    void DisableForReset(std::uint32_t t)override{++reset_disabled;tasks.at(t).enabled=false;}
    std::uint32_t Identity(std::uint32_t)const override{return 0;}
    bool Processed(std::uint32_t)const override{return true;}
    void Prepare(std::uint32_t t)override{Check(!tasks.at(t).prepared);tasks.at(t).prepared=true;if(on_prepare)on_prepare(t);}
    void BeginWaiting(std::uint32_t t)override{Check(tasks.at(t).prepared);tasks.at(t).waiting=true;}
    void Update(std::uint32_t t,float)override{auto& task=tasks.at(t);Check(task.waiting);if(on_update)on_update(t);if(++task.ticks==2)task.ready=true;}
    void Stop(std::uint32_t t)override{Check(tasks.at(t).ready);}
    std::uint32_t ResultEvent(std::uint32_t t)override{return tasks.at(t).successor;}
    void Cancel(std::uint32_t t)override{Check(tasks.erase(t)==1);++cancelled;}
};
}
int main(){
    OriginalCombatData data;OriginalCombatRecord skill;
    for(const auto* name:{"ID","TYPE","TRIGER","FUNCTION","ATTACHED_SKILL","MUTEX_ID","STATUS_ID"})skill.fields.emplace(name,0u);
    skill.fields.emplace("EXIST_TIME",0xffffffffu);
    for(const auto* name:{"EF","BIND","EF1","BIND1"})skill.fields.emplace(name,std::string{});
    for(unsigned i=1;i<=9;++i)skill.fields.emplace("SKILL_PARAM_"+std::to_string(i),0.0f);
    skill.fields["ID"]=9000u;data.skills.emplace(9000,std::move(skill));pal4::RandomNumberGenerator random;
    CombatSkillSystemOwner skills(data,random,std::filesystem::temp_directory_path());
    (void)skills.Construct();CombatActorRegistry actors;Domain domain,second;
    {
        CombatTaskQueue empty(actors,skills);Domain late;Check(empty.ReadyForRetirement());
        empty.BindIdentityAction([](std::uint32_t){throw std::logic_error("unexpected identity action");});
        Check(!empty.ReadyForRetirement());empty.UnbindIdentityAction();Check(empty.ReadyForRetirement());
        bool rejected{};try{(void)empty.Register(0x6000);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected);empty.ResetFlags();empty.CleanupQueued();
        late.tasks.emplace(0x6000,Domain::Task{});empty.BindDomain(late);Check(!empty.ReadyForRetirement());
        (void)empty.Register(0x6000);empty.CleanupQueued();empty.UnbindDomain(late);
        rejected=false;try{(void)empty.Register(0x6000);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected && empty.ReadyForRetirement());
    }
    domain.tasks.emplace(0x1000,Domain::Task{});second.tasks.emplace(0x2000,Domain::Task{});
    domain.tasks.at(0x1000).successor=0x2000;
    {
        CombatTaskQueue queue(actors,skills,domain);
        Check(queue.Uses(actors,skills));
        queue.BindDomain(second);
        Check(queue.Register(0x1000)==0x1000 && queue.Count()==1);
        const auto observed=queue.Observe();
        Check(observed.size()==1 && observed[0].task==0x1000 && observed[0].actor==0 && !observed[0].ready && observed[0].enabled);
        Check(queue.Count()==1 && domain.tasks.at(0x1000).ticks==0);
        queue.Update(0.016f);Check(queue.Contains(0x1000) && domain.tasks.at(0x1000).ticks==1);
        queue.Update(0.016f);Check(queue.Contains(0x2000) && !queue.Contains(0x1000) && domain.cancelled==1);
        queue.Update(0.016f);queue.Update(0.016f);Check(queue.Count()==0 && domain.cancelled==1 && second.cancelled==1);
        domain.tasks.emplace(0x3000,Domain::Task{});domain.tasks.emplace(0x4000,Domain::Task{});
        (void)queue.Register(0x3000);(void)queue.Register(0x4000);
        // Both fixture tasks use identity zero, so original registration
        // disables the earlier task. Establish two active tasks explicitly.
        Check(!domain.tasks.at(0x3000).enabled && domain.tasks.at(0x4000).enabled);
        domain.SetEnabled(0x3000,true);
        bool reset_observed{};
        domain.on_update=[&](std::uint32_t task){if(task==0x3000){Check(queue.IsDispatching());queue.ResetFlags();
            reset_observed=domain.reset_disabled==2 && !domain.tasks.at(0x3000).enabled &&
                !domain.tasks.at(0x4000).enabled && domain.tasks.at(0x4000).ticks==0;}};
        queue.Update(0.016f);
        Check(reset_observed && !queue.IsDispatching() && queue.Count()==0 && !domain.tasks.contains(0x3000) && !domain.tasks.contains(0x4000));
        domain.on_update={};queue.Clear();
        domain.tasks.emplace(0x5000,Domain::Task{});(void)queue.Register(0x5000);
        queue.ResetFlags();Check(!domain.tasks.at(0x5000).enabled && domain.reset_disabled==2);
        queue.CleanupQueued();Check(queue.Count()==0 && !domain.tasks.contains(0x5000));
        // RegisterEvent prepares the incoming task before appending it. A real
        // combat reset can synchronously run here and disable existing tasks.
        domain.tasks.emplace(0x5100,Domain::Task{});domain.tasks.emplace(0x5200,Domain::Task{});
        (void)queue.Register(0x5100);
        bool registration_reset_observed{};
        domain.on_prepare=[&](std::uint32_t task){if(task==0x5200){
            domain.SetEnabled(0x5100,true);
            const auto disabled_before=domain.reset_disabled;
            queue.ResetFlags();
            registration_reset_observed=domain.reset_disabled==disabled_before+1u &&
                !domain.tasks.at(0x5100).enabled && !queue.Contains(0x5200);
        }};
        (void)queue.Register(0x5200);
        Check(registration_reset_observed && queue.Contains(0x5200));
        domain.on_prepare={};queue.Clear();
        domain.tasks.emplace(0x6000,Domain::Task{});second.tasks.emplace(0x7000,Domain::Task{});domain.tasks.emplace(0x8000,Domain::Task{});
        domain.tasks.at(0x6000).successor=0x7000;
        second.on_prepare=[&](std::uint32_t task){if(task==0x7000)Check(queue.Register(0x8000)==0x8000);};
        (void)queue.Register(0x6000);queue.Update(0.016f);queue.Update(0.016f);
        Check(queue.Count()==2 && queue.Contains(0x7000) && queue.Contains(0x8000));
        second.on_prepare={};queue.Clear();
        queue.UnbindDomain(second);
    }
    skills.Destroy();
}
