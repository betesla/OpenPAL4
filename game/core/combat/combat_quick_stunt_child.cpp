#include "core/combat/combat_quick_stunt_child.h"
#include "core/combat/stunt_task.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
CombatQuickStuntChild::CombatQuickStuntChild(CombatActorRegistry& actors,CombatStuntEffectServices services,
        std::uint32_t task,std::uint32_t record,CombatStuntEffectRecord data,
        std::uint32_t source,std::uint32_t target)
    :effect_(actors,std::move(services)),task_(task){
    effect_.Begin(data,source,target);
    effect_.BindEmbedded(task,record);
}
CombatQuickStuntChild::~CombatQuickStuntChild(){if(!closed_)effect_.Close();}
std::uint8_t CombatQuickStuntChild::Start(){
    if(closed_ || attempted_)throw std::logic_error("Quick Stunt child already started or closed");
    // Claim execution before callbacks: a partial cost or effect cannot be
    // safely retried after an exception or a reentrant callback.
    attempted_=true;
    return pal4::StuntTask::Process(task_,effect_.EmbeddedRuntime());
}
void CombatQuickStuntChild::Close(){if(closed_)return;effect_.Close();closed_=true;}
}
