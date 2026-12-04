#include "core/combat/native_combat_action_children.h"
#include "core/combat/combat_script_task_operations.h"
#include "core/combat/quick_attack_task.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F>void Reject(F&& callback){bool rejected{};try{callback();}catch(const std::logic_error&){rejected=true;}Check(rejected,"operation must reject");}
}
int main()try{
    const auto unused_move=[](auto,const auto&){throw std::runtime_error("quick attack must not require movement");};
    const auto unused_protect=[](auto,auto,auto){throw std::runtime_error("quick attack must not invoke protection child");};
    pal4::NativeCombatActionChildren children(unused_move,unused_protect);
    Reject([&]{children.Create(pal4::QuickAttackChildFactory::kVtable);});
    unsigned calls{};bool fail{};
    children.BindQuickAttack([&](unsigned child){
        ++calls;
        Check(*reinterpret_cast<unsigned*>(child)==pal4::NormalAttackTask::kVtable,"original quick factory creates NormalAttackTask");
        Check(*reinterpret_cast<unsigned*>(child+60u)==101u&&*reinterpret_cast<unsigned*>(child+64u)==202u,"configured actor operands reach processor");
        Check(*reinterpret_cast<unsigned char*>(child+72u)==1u&&*reinterpret_cast<unsigned char*>(child+73u)==0u,"selection/mode bytes retained");
        Reject([&]{children.Destroy(child);}); // callback cannot retire the live dispatch owner
        if(fail)throw std::runtime_error("processor failure");
    });
    pal4::GomTaskBase base(children.BaseRuntime());
    pal4::GomTaskContainer container(children.ContainerRuntime(),base);
    for(unsigned pass=0;pass<3;++pass){
        pal4::GomTaskContainerState list{};container.Initialize(list,0u);
        const auto address=static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(&list));
        const auto child=children.Create(pal4::QuickAttackChildFactory::kVtable);
        auto& task=children.ContainerRuntime().TaskAt(child);
        Reject([&]{children.BindQuickAttack([](unsigned){});});
        Reject([&]{children.ConfigureQuickAttack(child,0u,202u,1u,0u);});
        children.ConfigureQuickAttack(child,101u,202u,1u,0u);
        (void)container.AddTaskAndInitialize(list,address,task,child,"",{1u,0.f,0.f});
        Reject([&]{children.Destroy(child);}); // only the containing list can retire linked children
        (void)container.BeginWaiting(list);
        const auto before=calls;fail=pass==1;
        bool failed{};try{(void)container.Update(list,.017f);}catch(const std::runtime_error&){failed=true;}
        Check(failed==fail&&calls==before+1u,"real GOM invokes processor and propagates its failure");
        Reject([&]{children.ConfigureQuickAttack(child,101u,202u,1u,0u);});
        fail=false;
        if(!failed){for(unsigned i=0;i<4;++i)(void)container.Update(list,.017f);Check(list.ready&&calls==before+1u,"completed child does not replay attack");}
        (void)container.Destroy(list);
        Check(children.Count()==0u&&children.OwnedAllocations()==0u,"normal/exception cleanup releases child, name, node and sentinel");
    }
    const auto unlinked=children.Create(pal4::QuickAttackChildFactory::kVtable);
    children.Destroy(unlinked);Check(children.OwnedAllocations()==0u,"unlinked child can be cancelled");
    children.Close();Reject([&]{children.Create(pal4::QuickAttackChildFactory::kVtable);});
    std::cout<<"QuickAttack native GOM child ownership, dispatch and failure cleanup passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
